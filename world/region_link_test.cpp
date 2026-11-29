// Presence links added while running (relay.h, Relay::addLink and RelayConfig::regionLinks), as a region's servers get
// them from the directory: two or three relays on presence_test.cpp's network in memory, with no link configured at
// the start. Links handed over at a tick bring the servers' broadcast players to each other as configured links do; the
// same link again changes nothing, a server that moved takes the link to its new address, and nothing outside the
// checks (a bad name or key, a name another link has, a full table, no address) adds a link.
#define main presence_tests_main
#include "presence_test.cpp"
#undef main
#include <utility>

namespace {
const char* Key="region-key-of-north-and-south";
RelayLink to(const Net::Server& peer,const std::string& key,const std::string& name){
    RelayLink l;l.name=name;l.key=key;l.peer=peer.address;return l;}

// Links found later: each relay's tick takes whatever its server's list holds.
void found(){
    Net net;auto& north=net.server("north",0);auto& south=net.server("south",5000);
    std::vector<RelayLink> forNorth,forSouth;
    north.config.regionLinks=[&]{return std::exchange(forNorth,{});};south.config.regionLinks=[&]{return std::exchange(forSouth,{});};
    net.startAll();
    auto& bea=net.add(north,7,"Bea",{0,0,0});auto& carl=net.add(south,9,"Carl",{10,0,0});net.add(south,11,"Far",{4000,0,0});
    net.run(2000);
    CHECK(north.relay->links()==0&&south.relay->links()==0&&bea.client->nearby().empty());
    forNorth.push_back(to(south,Key,"south"));forSouth.push_back(to(north,Key,"north"));net.run(3000);
    CHECK(north.relay->links()==1&&south.relay->links()==1&&north.relay->linkUp(0)&&south.relay->linkUp(0));
    uint64_t beaThere=south.relay->remoteId(0,7),carlThere=north.relay->remoteId(0,9);
    CHECK(beaThere&&carlThere&&carl.sees(beaThere)&&bea.sees(carlThere));
    CHECK(carl.nickOf(beaThere)=="Bea \xc2\xb7 north"&&bea.nickOf(carlThere)=="Carl \xc2\xb7 south");
    CHECK(!north.relay->exports(0,8)&&north.relay->remoteId(0,11)==0&&bea.client->nearby().size()==1);
    // Told again at every poll of the directory: nothing changes.
    for(int i=0;i<3;++i){forNorth.push_back(to(south,Key,"south"));forSouth.push_back(to(north,Key,"north"));net.run(500);}
    CHECK(north.relay->links()==1&&south.relay->links()==1&&north.relay->linkUp(0)&&bea.sees(carlThere)&&north.relay->remotePlayers()==1);
}

// A region of three: every pair is linked and each player sees both others' players.
void three(){
    Net net;auto& a=net.server("alpha",0);auto& b=net.server("bravo",3000);auto& c=net.server("charlie",-2000);
    std::vector<RelayLink> forA,forB,forC;
    a.config.regionLinks=[&]{return std::exchange(forA,{});};b.config.regionLinks=[&]{return std::exchange(forB,{});};c.config.regionLinks=[&]{return std::exchange(forC,{});};
    net.startAll();
    auto& pa=net.add(a,1,"Ann",{0,0,0});auto& pb=net.add(b,2,"Ben",{10,0,0});auto& pc=net.add(c,3,"Cy",{0,0,10});
    forA={to(b,"key-alpha-bravo","bravo"),to(c,"key-alpha-charlie","charlie")};forB={to(a,"key-alpha-bravo","alpha"),to(c,"key-bravo-charlie","charlie")};
    forC={to(a,"key-alpha-charlie","alpha"),to(b,"key-bravo-charlie","bravo")};
    net.run(4000);
    CHECK(a.relay->links()==2&&b.relay->links()==2&&c.relay->links()==2);
    CHECK(pa.client->nearby().size()==2&&pb.client->nearby().size()==2&&pc.client->nearby().size()==2);
}

void rules(){
    Net net;auto& north=net.server("north",0);auto& south=net.server("south",0);net.startAll();
    auto& relay=*north.relay;using A=Relay::Added;
    CHECK(relay.addLink(to(south,Key,"south"))==A::Added&&relay.links()==1);
    CHECK(relay.addLink(to(south,Key,"south"))==A::Same&&relay.links()==1);
    CHECK(relay.addLink(to(south,Key,"renamed"))==A::Same&&relay.links()==1);   // one key, one link
    CHECK(relay.addLink(to(south,"another-key-1234","south"))==A::Refused&&relay.links()==1);   // one name, one link
    RelayLink bad=to(south,"short","other");CHECK(relay.addLink(bad)==A::Refused);
    bad=to(south,"a-key-of-8-or-more","bad name");CHECK(relay.addLink(bad)==A::Refused);
    bad=to(south,"a-key-of-8-or-more","");CHECK(relay.addLink(bad)==A::Refused);
    bad=to(south,"a-key-of-8-or-more","nobudget");bad.budget=100;CHECK(relay.addLink(bad)==A::Refused);
    bad=to(south,"a-key-of-8-or-more","noplayers");bad.players=0;CHECK(relay.addLink(bad)==A::Refused);
    bad=to(south,"a-key-of-8-or-more","noaddress");bad.peer={};CHECK(relay.addLink(bad)==A::Refused);
    CHECK(relay.links()==1);
    for(size_t i=1;i<LinksMax;++i)CHECK(relay.addLink(to(south,"key-number-"+std::to_string(i),"peer"+std::to_string(i)))==A::Added);
    CHECK(relay.links()==LinksMax);
    CHECK(relay.addLink(to(south,"key-one-too-many","peer-extra"))==A::Refused&&relay.links()==LinksMax);
}

// A server that came back at another address: its link follows, and the old session is gone.
void moved(){
    Net net;auto& north=net.server("north",0);auto& south=net.server("south",0);
    std::vector<RelayLink> forNorth,forSouth;
    north.config.regionLinks=[&]{return std::exchange(forNorth,{});};south.config.regionLinks=[&]{return std::exchange(forSouth,{});};
    net.startAll();net.add(north,7,"Bea",{0,0,0});net.add(south,9,"Carl",{10,0,0});
    forNorth.push_back(to(south,Key,"south"));forSouth.push_back(to(north,Key,"north"));net.run(3000);
    CHECK(north.relay->linkUp(0)&&north.relay->remotePlayers()==1);
    auto elsewhere=to(south,Key,"south");elsewhere.peer.port=9100;
    CHECK(north.relay->addLink(elsewhere)==Relay::Added::Moved&&!north.relay->linkUp(0)&&north.relay->remotePlayers()==0&&north.relay->links()==1);
    CHECK(north.relay->addLink(elsewhere)==Relay::Added::Same);
}
}

int main(){
    for(auto test:{found,three,rules,moved}){
        try{test();}catch(const std::exception& e){std::fprintf(stderr,"linked presence oracle: exception %s\n",e.what());++failures;}}
    if(failures)return 1;
    std::puts("region link tests passed");return 0;
}
