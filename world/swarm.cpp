#include "swarm.h"
#include "front.h"
#include "api.h"
#include "../core/core.h"
#include <algorithm>
#include <cstdio>
#include <ctime>
#include <memory>
#include <random>
#include <set>
#include <stdexcept>
#include <sys/resource.h>
namespace world::swarm {
namespace {
using json::Value;
namespace bc=ds::broadcast;
constexpr int64_t Epoch=1800000000;
// Budgets: three times the worst of six 30-player, 180-second runs, two at a time under make -j2 (swarm-measure)
// on the development PC while other builds ran (load average 11 on 16 CPUs). Measured worst: 41.6 us of CPU per
// HTTP request, 6.34 us per relay datagram, 4.86 us per relay tick, 61976 KiB peak resident memory. README "Many players at once".
constexpr double HttpBudgetMicroseconds=125,DatagramBudgetMicroseconds=19,TickBudgetMicroseconds=15;
constexpr size_t PeakBudgetKiB=186000;
void require(bool good,const std::string& why){if(!good)throw std::runtime_error(why);}
Value object(std::initializer_list<std::pair<std::string,Value>> fields){
    Value v=Value::object();for(const auto& f:fields)v.set(f.first,f.second);return v;
}
Value array(std::initializer_list<Value> fields){Value v=Value::array();for(const auto& f:fields)v.push(f);return v;}
struct Player {
    std::string key,id,session,notice,signVersion,eventVersion;
    uint64_t relay=0;RelayAddress address;
    uint32_t stream=0,ack=0,hello=0,publish=0;
    std::set<std::string> inventory;
    size_t pingNews=0,likeNews=0;
};
struct Item {
    size_t giver=0,winner=0,rival=0;
    std::string ref,handover,lost,locker;
};
// The same adapters as openstrand-server's main: spotted/online/viewer join the relay and world.
class Swarm {
public:
    explicit Swarm(Options o):options(o),random(o.seed),w([this]{return "swarmtoken"+std::to_string(++tokens);}),front(w,"swarm"){
        require(o.players>=3&&o.players<=128,"players must be 3..128");
        require(o.seconds>=10&&o.seconds<=300&&o.seconds%10==0,"seconds must be a multiple of 10 in 10..300");
        require(o.players*(o.seconds/10)<=600,"at most 600 cargo cycles, so the bounded like history retains every delivery");
        Policy policy=presetPolicy("friends");policy.identity="none";w.setPolicy(policy);
        RelayConfig c;c.token="swarm";c.nearCap=32;
        c.spotted=[this](uint64_t id,uint32_t area,const std::array<double,3>& at,bool yaw,double facing,const std::string& name){
            auto spot=relaySpot(at,yaw,facing,nowSeconds());spot.name=name;spot.area=area;w.noteSpot(id,spot);};
        c.online=[this](std::vector<std::string> names){w.setOnline(std::move(names));};
        c.viewer=[this](uint64_t id){return relayViewer(w,id,false);};
        relay=std::make_unique<Relay>(c,[this](const RelayAddress& to,const uint8_t* data,size_t size){receive(to,data,size);});
        players.reserve(o.players);
        for(size_t i=0;i<o.players;++i){
            Player p;p.key="swarm"+std::to_string(i);p.id=playerId(p.key);p.relay=uint64_t(i+1);
            p.address={0x7f000001,uint16_t(20000+i)};addresses[p.address]=i;
            p.session=raw("GET","/swarm/k/"+p.key+"/auth/ds?display_name="+p.key).get("session").get("token").string();
            p.notice=raw("POST","/swarm/coop/notice-token",object({{"player",p.key}})).get("token").string();
            require(!p.session.empty()&&!p.notice.empty(),"sign-in credentials");players.push_back(std::move(p));
        }
    }
    Report run(){
        // Every 50 ms all players publish moving presence; every ten seconds all start a cargo cycle.
        for(ms=100000;ms<100000+uint64_t(options.seconds)*1000;ms+=50){
            const unsigned elapsed=unsigned(ms-100000);
            for(auto i:order()){
                auto& p=players[i];
                if(elapsed%500==0){bc::Hello h;h.base.id=p.relay;h.base.token="swarm";h.base.nickname=p.key;
                    h.base.sequence=++p.hello;h.base.stream=p.stream;h.base.ack=p.ack;h.base.area=2;h.base.havePosition=true;
                    h.base.position=position(i);h.game=ds::GameBuild;h.t0=ms;send(i,bc::encode(h));}
                ds::Packet packet;packet.kind=ds::Kind::Presence;packet.state.position=position(i);packet.state.action=3;
                const auto bytes=ds::encode(packet);const auto presence=bc::presenceOf(bytes.data());
                bc::Update u;u.player=p.relay;u.sequence=++p.publish;u.stamp=ms;u.parts=bc::HasPresence;u.presence=presence.data();
                send(i,bc::encodePublish(u));
                if(elapsed>=1000&&elapsed%5000==1000){bc::Signal s;s.player=p.relay;s.serial=elapsed;
                    s.kind=(elapsed/5000)%2?bc::SignalKind::Like:bc::SignalKind::Ping;
                    s.target=s.kind==bc::SignalKind::Like?players[(i+1)%players.size()].relay:0;s.place=position(i);
                    send(i,bc::encodeSignal(s));if(s.kind==bc::SignalKind::Like)++report.likes;else ++report.pings;}
            }
            const auto start=std::clock();relay->tick(ms);measure(report.ticks,start);
            if(elapsed%1000==0){
                const unsigned phase=(elapsed/1000)%10;
                if(phase==0)begin(elapsed/10000);
                if(phase==1)compete();
                if(phase==2)release();
                if(phase==3)finish();
                if(phase%2==0)reads();
                // Keep accepted/released hand-overs and missions across a simulated restart, then continue.
                if(elapsed==2000||elapsed==(options.seconds/20)*10000+2000)roundTrip();
            }
        }
        audit();pressure();audit();roundTrip();
        report.published=relay->stats().published;
        require(relay->players()==players.size(),"all signed-in stand-ins present in the relay");
        require(report.published==players.size()*options.seconds*20,"all 20 Hz presence updates accepted");
        require(relay->stats().signals==report.pings+report.likes&&relay->stats().signalsRefused==0,"all in-rate pings/likes accepted");
        for(auto& p:players){require(p.pingNews>0&&p.likeNews>0,"each stand-in received pings and targeted likes");
            require(relay->shown(p.relay)<=32,"relay per-player shown cap");}
        struct rusage usage{};require(getrusage(RUSAGE_SELF,&usage)==0,"peak memory measurement");report.peakKiB=size_t(usage.ru_maxrss);
        if(options.budgets){
            require(report.http.microseconds()<=HttpBudgetMicroseconds,"mean HTTP CPU budget (microseconds/request)");
            require(report.datagrams.microseconds()<=DatagramBudgetMicroseconds,"mean relay CPU budget (microseconds/datagram)");
            require(report.ticks.microseconds()<=TickBudgetMicroseconds,"mean relay tick CPU budget (microseconds/tick)");
            require(report.peakKiB<=PeakBudgetKiB,"peak resident memory budget (KiB)");
        }
        return report;
    }
private:
    Options options;std::mt19937 random;unsigned tokens=0;World w;Front front;std::unique_ptr<Relay> relay;
    std::vector<Player> players;std::map<RelayAddress,size_t> addresses;std::vector<Item> items;
    Report report;uint64_t ms=100000;size_t rounds=0;
    int64_t nowSeconds() const {return Epoch+int64_t((ms-100000)/1000);}
    static void measure(Timing& t,std::clock_t start){++t.requests;t.cpuSeconds+=double(std::clock()-start)/CLOCKS_PER_SEC;}
    std::vector<size_t> order(){std::vector<size_t> out;for(size_t i=0;i<players.size();++i)out.push_back(i);std::shuffle(out.begin(),out.end(),random);return out;}
    std::array<double,3> position(size_t i) const {return {double(i%8)*.5+double(ms%10000)/10000,0,double(i/8)*.5};}
    Value raw(const std::string& method,const std::string& target,const Value& body=Value(),const std::string& credential="",bool gateway=false,int status=200){
        Request q;q.method=method;q.target=target;if(!body.isNull())q.body=body.dump();q.headers["host"]="127.0.0.1";
        if(!credential.empty())q.headers[gateway?"authorization":"x-coop-token"]=gateway?"Bearer "+credential:credential;
        const auto start=std::clock();const auto r=front.handle(q,nowSeconds());const auto end=std::clock();
        ++report.http.requests;report.http.cpuSeconds+=double(end-start)/CLOCKS_PER_SEC;
        const auto name=target.compare(0,9,"/swarm/k/")==0?std::string("/auth/ds"):target.substr(0,target.find('?'));
        auto& t=report.calls[name];++t.requests;t.cpuSeconds+=double(end-start)/CLOCKS_PER_SEC;
        require(r.status==status,target+" expected "+std::to_string(status)+", got "+std::to_string(r.status)+": "+r.body);
        return json::parse(r.body);
    }
    Value game(size_t p,const char* call,const Value& body,int status=200){return raw("POST",std::string("/swarm/gate/e/")+call,body,players[p].session,true,status);}
    Value mod(size_t p,const char* call,const Value& body,int status=200){return raw("POST",std::string("/swarm/coop/")+call,body,players[p].notice,false,status);}
    Value read(size_t p,const std::string& call){return raw("GET","/swarm/coop/"+call,Value(),players[p].notice);}
    void send(size_t p,const ds::relay::Buffer& b){const auto start=std::clock();relay->receive(players[p].address,b.data(),b.size(),ms);measure(report.datagrams,start);}
    void receive(const RelayAddress& address,const uint8_t* data,size_t size){
        auto found=addresses.find(address);require(found!=addresses.end(),"relay destination belongs to a stand-in");
        auto& p=players[found->second];bc::Message m;
        require(bc::parse(data,size,m)==ds::relay::Error::None,"relay output decodes");
        if(m.type==bc::Type::Welcome)p.stream=m.welcome.base.stream;
        if(m.type==bc::Type::Roster){require(m.roster.stream==p.stream,"roster stream");p.ack=m.roster.first+uint32_t(m.roster.events.size())-1;}
        if(m.type==bc::Type::Frame)require(size<=1200,"broadcast frame byte budget");
        if(m.type==bc::Type::Signalled){require(m.signal.player!=p.relay,"signal never echoes to its sender");
            if(m.signal.kind==bc::SignalKind::Like){require(m.signal.target==p.relay,"like reaches only its target");++p.likeNews;}else ++p.pingNews;}
    }
    Value mission(bool locker,int64_t hash) const {
        return object({{"mid",0},{"qid",locker?40:100},{"mt","LostObject"},{"omt","Private"},{"aid",2},{"sid",locker?1201:-1},{"eid",-1},
            {"b",array({object({{"nm",hash},{"x",1000},{"y",2000},{"z",0}})})}});
    }
    Value offer(size_t p,const std::string& ref) const {return object({{"op","offer"},{"ref",ref},{"to",""},{"me",handover::hex(players[p].relay)},
        {"hash",12345},{"x",1},{"y",0},{"z",1},{"area",2}});}
    Value handstep(const char* op,const std::string& id) const {return object({{"op",op},{"id",id}});}
    Value accept(size_t p,const std::string& id) const {auto v=handstep("accept",id);v.set("me",handover::hex(players[p].relay));v.set("x",1);v.set("y",0);v.set("z",1);v.set("area",2);return v;}
    Value progress(size_t owner,const std::string& id,const char* state) const {return object({{"cr",players[owner].id},{"id",id},{"pr",state},{"bgs",Value::array()},{"did",7},{"qid",100}});}
    Value add(size_t p,const Value& list,int status=200){return game(p,"addMissions",object({{"ms",list}}),status);}
    void begin(unsigned round){
        ++rounds;
        for(auto p:order()){
            Item item;item.giver=p;item.winner=(p+1+round%(players.size()-1))%players.size();
            item.rival=(item.winner+1)%players.size();if(item.rival==p)item.rival=(item.rival+1)%players.size();
            item.ref="round"+std::to_string(round)+"p"+std::to_string(p);players[p].inventory.insert(item.ref);
            auto m=add(p,array({mission(false,10000+int64_t(round)),mission(true,20000+int64_t(round))}));
            require(m.get("ms").items().size()==2,"mixed lost/locker add answers in order");
            item.lost=m.get("ms").items()[0].get("id").string();item.locker=m.get("ms").items()[1].get("id").string();
            item.handover=mod(p,"handover",offer(p,item.ref)).get("id").string();
            require(!item.handover.empty()&&mod(p,"handover",offer(p,item.ref)).get("id").string()==item.handover,"offer retry is the same cargo");
            auto sign=game(p,"createObject",object({{"t","t"},{"q",226},{"px",1000},{"py",2000},{"pz",0},{"st","Type1001"}}));
            game(item.winner,"sendLike",object({{"oid",sign.get("id")},{"ot","t"},{"lp",1},{"lp2",0},{"idx",0}}));
            Value counts=Value::array();for(size_t k=0;k<SupplyCounts;++k)counts.push(int64_t(round+k+1));
            mod(p,"events",object({{"kind","supply"},{"key",int64_t(round%4+1)},{"value",1},{"data",counts}}));
            items.push_back(std::move(item));
        }
    }
    void compete(){
        for(size_t k=items.size()-players.size();k<items.size();++k){auto& a=items[k];
            // Both contenders see the available missions before either claims them (a stale-read race).
            for(auto p:{a.winner,a.rival}){
                auto f=game(p,"findMissions",object({{"areaId",2},{"qids",array({40,100})},{"limit",200}}));
                bool lost=false,locker=false;for(auto& m:f.get("missions").items()){lost|=m.get("id").string()==a.lost;locker|=m.get("id").string()==a.locker;}
                require(lost&&locker,"both contenders find the same cargo before taking");
            }
            mod(a.winner,"handover",accept(a.winner,a.handover));mod(a.winner,"handover",accept(a.winner,a.handover));
            mod(a.rival,"handover",accept(a.rival,a.handover),409);
            for(auto id:{a.lost,a.locker}){
                auto v=game(a.winner,"setMissionProgress",progress(a.giver,id,"Progress"));
                require(v.get("wkr").string()==players[a.winner].id,"winning mission worker");
                game(a.winner,"setMissionProgress",progress(a.giver,id,"Progress"));
                game(a.rival,"setMissionProgress",progress(a.giver,id,"Progress"),409);
            }
        }
    }
    void release(){
        for(size_t k=items.size()-players.size();k<items.size();++k){auto& a=items[k];
            mod(a.giver,"handover",handstep("released",a.handover));mod(a.giver,"handover",handstep("released",a.handover));
            require(players[a.giver].inventory.erase(a.ref)==1,"giver releases exactly one item");
        }
    }
    void finish(){
        for(size_t k=items.size()-players.size();k<items.size();++k){auto& a=items[k];
            mod(a.winner,"handover",handstep("received",a.handover));mod(a.winner,"handover",handstep("received",a.handover));
            require(players[a.winner].inventory.insert(a.ref).second,"taker receives exactly one item");
            for(auto id:{a.lost,a.locker}){
                game(a.winner,"setMissionProgress",progress(a.giver,id,"Success"));
                game(a.winner,"setMissionProgress",progress(a.giver,id,"Success"));
                game(a.rival,"setMissionProgress",progress(a.giver,id,"Success"),409);
            }
            ++report.handovers;++report.deliveries;++report.lockerTakes;
        }
    }
    void reads(){
        for(auto i:order()){
            auto& p=players[i];
            auto map=read(i,"map?area=2&x=0&y=0");require(map.get("players").items().size()<=MapPlayersMax,"map cap");
            if(ms>101000)require(map.get("players").items().size()>=players.size()-1,"fresh presence on map");
            auto signs=read(i,"signs?since="+p.signVersion);p.signVersion=signs.get("version").string();
            require(signs.get("signs").items().size()<=SignsFullMax,"sign read cap");
            auto events=read(i,"events?since="+p.eventVersion);p.eventVersion=events.get("version").string();
            read(i,"handover?relay="+handover::hex(p.relay));read(i,"lost");
            game(i,"getOrderedMissions",Value::object());game(i,"getMissionsInProgress",Value::object());
        }
    }
    void audit(){
        const auto state=w.snapshot();std::map<std::string,Value> handovers,lost,lockers;
        for(auto& h:state.get("handovers").items())handovers.emplace(h.get("id").string(),h);
        for(auto& m:state.get("missions").items())lost.emplace(m.get("id").string(),m);
        for(auto& m:state.get("lockers").get("missions").items())lockers.emplace(m.get("id").string(),m);
        require(report.handovers==items.size()&&handovers.size()==items.size(),"all hand-overs completed with one record per item");
        for(auto& a:items){
            size_t owners=0;for(auto& p:players)owners+=p.inventory.count(a.ref);
            require(owners==1&&players[a.winner].inventory.count(a.ref),"cargo has exactly one final owner");
            const auto& h=handovers.at(a.handover);
            require(h.get("state").string()=="done"&&h.get("giver").string()==players[a.giver].id&&h.get("taker").string()==players[a.winner].id,"server hand-over agrees with sole owner");
            if(a.lost.empty())continue;   // the hand-over cap probes carry no lost/locker mission
            const auto& l=lost.at(a.lost);
            require(l.get("pr").string()=="Success"&&l.get("delivered_by").string()==players[a.winner].id&&l.get("wkr").string()==players[a.winner].id,"lost cargo delivered once by winning worker");
            const auto& box=lockers.at(a.locker);
            require(box.get("state").string()=="Success"&&box.get("worker").string()==players[a.winner].id,"locker first winner retained");
            size_t rewards=0;for(auto& like:state.get("likes").items())if(like.get("object").string()==a.lost){
                ++rewards;require(like.get("points").integer()==lost::LikesPerDelivery&&like.get("from").string()==players[a.winner].id,"delivery reward belongs to winner");}
            // The history is bounded. For this workload every delivery remains in it (at most 1800 entries).
            require(rewards==1,"lost-cargo mission rewarded exactly once despite duplicate Success");
        }
        std::map<std::string,size_t> lostCounts,lockerCounts,objectCounts,supplyCounts,liveCounts;
        for(auto& e:lost)++lostCounts[e.second.get("cr").string()];
        for(auto& e:lockers)++lockerCounts[e.second.get("creator").string()];
        for(auto& e:state.get("objects").items())++objectCounts[e.get("creator").string()];
        for(auto& e:state.get("supply").items())++supplyCounts[e.get("by").string()];
        for(auto& e:handovers)if(e.second.get("state").string()=="open"||e.second.get("state").string()=="accepted"||e.second.get("state").string()=="released")++liveCounts[e.second.get("giver").string()];
        for(auto& p:players){require(lostCounts[p.id]<=lost::MaxPerPlayer,"per-player lost mission cap");require(lockerCounts[p.id]<=LockersPerPlayer,"per-player locker cap");
            require(objectCounts[p.id]<=MaxObjectsPerPlayer,"per-player object cap");require(supplyCounts[p.id]<=SupplyPerPlayer,"per-player supply cap");require(liveCounts[p.id]<=handover::PerGiver,"per-giver hand-over cap");}
        require(lockers.size()<=LockersMax&&lost.size()<=lost::MaxMissions&&handovers.size()<=handover::MaxOffers,"global mission/hand-over caps");
    }
    void pressure(){
        // Boundary probes use real requests in the populated world, including one beyond each cap.
        size_t mine=rounds;
        while(mine<lost::MaxPerPlayer){Value list=Value::array();size_t n=std::min(lost::MaxPerCall,lost::MaxPerPlayer-mine);
            for(size_t i=0;i<n;++i)list.push(mission(false,90000));
            add(0,list);mine+=n;}
        add(0,array({mission(false,90000)}),403);
        mine=rounds;
        while(mine<LockersPerPlayer+1){Value list=Value::array();size_t n=std::min(LockerBatch,LockersPerPlayer+1-mine);
            for(size_t i=0;i<n;++i)list.push(mission(true,90001));
            add(0,list);mine+=n;}
        Value counts=Value::array();for(size_t i=0;i<SupplyCounts;++i)counts.push(1);
        for(size_t i=std::min<size_t>(rounds,4);i<=SupplyPerPlayer;++i)
            mod(0,"events",object({{"kind","supply"},{"key",int64_t(i+1)},{"value",1},{"data",counts}}),i==SupplyPerPlayer?429:200);
        for(size_t i=rounds;i<=MaxObjectsPerPlayer;++i)
            game(0,"createObject",object({{"t","t"},{"q",226},{"px",1},{"py",2},{"pz",0},{"st","Type1001"}}),i==MaxObjectsPerPlayer?403:200);
        const size_t first=items.size();
        for(size_t i=0;i<handover::PerGiver;++i){
            Item a;a.giver=0;a.winner=1;a.ref="cap"+std::to_string(i);players[0].inventory.insert(a.ref);
            a.handover=mod(0,"handover",offer(0,a.ref)).get("id").string();mod(1,"handover",accept(1,a.handover));items.push_back(std::move(a));}
        mod(0,"handover",offer(0,"capExtra"),429);
        for(size_t i=first;i<items.size();++i){auto& a=items[i];
            mod(0,"handover",handstep("released",a.handover));require(players[0].inventory.erase(a.ref)==1,"cap probe giver released one item");
            mod(1,"handover",handstep("received",a.handover));require(players[1].inventory.insert(a.ref).second,"cap probe taker received one item");++report.handovers;}
        const auto s=w.snapshot();size_t lc=0,bc=0,oc=0,sc=0;
        for(auto& m:s.get("missions").items())lc+=m.get("cr").string()==players[0].id;
        for(auto& m:s.get("lockers").get("missions").items())bc+=m.get("creator").string()==players[0].id;
        for(auto& m:s.get("objects").items())oc+=m.get("creator").string()==players[0].id;
        for(auto& m:s.get("supply").items())sc+=m.get("by").string()==players[0].id;
        require(lc==lost::MaxPerPlayer&&bc==LockersPerPlayer&&oc==MaxObjectsPerPlayer&&sc==SupplyPerPlayer,"boundary requests fill but never exceed each player's caps");
    }
    void roundTrip(){
        const std::string before=w.snapshot().dump();
        struct Close{void operator()(FILE* f)const{std::fclose(f);}};std::unique_ptr<FILE,Close> file(std::tmpfile());require(bool(file),"temporary world file opens");
        require(std::fwrite(before.data(),1,before.size(),file.get())==before.size()&&std::fflush(file.get())==0,"world file write");
        std::rewind(file.get());std::string text(before.size(),'\0');require(std::fread(text.data(),1,text.size(),file.get())==text.size(),"world file read");
        w.restore(json::parseFile(text,MaxWorldFileBytes));
        require(w.snapshot().dump()==before,"world file save/load round trip equal");report.fileBytes=before.size();
    }
};
}
Report run(const Options& options){return Swarm(options).run();}
}
