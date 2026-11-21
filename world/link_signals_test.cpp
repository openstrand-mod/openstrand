// Pings and likes across linked servers (relay.h, presence.h SIGNAL; README.md "Pings and likes across a link"), on
// the in-memory network of presence_test.cpp: two relays with real players' sides. A ping of a player of one server
// reaches the players of the other who are near and shown him, under his id there and with his server's name; a like
// reaches the one player it names on the other server, with the place that server has the sender at. Each server is the
// authority for its own players: the sender's checks his own player (rate, reach, a like's target near him), and the
// receiver checks everything again by its own rules, also when the linked server sends what its rules would not (the
// test forges such datagrams with the link's key). Nothing crosses unless both sides' link says signals.
#define main presence_tests_main
#include "presence_test.cpp"
#undef main

namespace {
// A player whose game asks to be shown nobody.
void hide(Net& net,Net::Peer& p){
    bc::ClientConfig c;c.id=p.id;c.token="group";c.nickname=p.nickname;c.build=p.build;c.game=p.game;c.show=bc::Show::Nobody;
    auto* raw=&p;p.client=std::make_unique<bc::Client>(c,[&net,raw](const uint8_t* d,size_t n){net.queue.push_back({raw->address,raw->server->address,Buffer(d,d+n)});});
    p.client->setState(bc::StateKind::Name,presence::nameBlob(p.nickname));}
size_t signalled(const Net::Peer& p){
    size_t n=0;for(auto& b:p.got){bc::Message m;if(bc::parse(b.data(),b.size(),m)==ds::relay::Error::None&&m.type==bc::Type::Signalled)++n;}
    return n;}
// A datagram the linked server could send, made with the link's key in its current session (a linked server is trusted
// for nothing it says of its own players: the receiver checks it as any other).
struct Forger {
    Net& net;Net::Server& from;Net::Server& to;std::string key;uint32_t last=0;
    void send(presence::Type type,const Buffer& body){
        auto k=presence::keyOf(key);presence::Header h,g;bool any=false;const uint8_t* b=nullptr;size_t n=0;
        for(auto& d:net.between){if(!(d.from==from.address)||!(d.to==to.address))continue;
            if(presence::open(d.bytes.data(),d.bytes.size(),k,g,b,n)&&g.receiver){h=g;any=true;last=std::max(last,g.sequence);}}
        CHECK(any);h.type=type;h.sequence=++last;
        auto out=presence::seal(h,body.data(),body.size(),k);net.raw(from.address,to,out);}
    void signal(uint64_t player,bc::SignalKind kind,uint32_t serial,uint64_t target,std::array<double,3> place){
        bc::Signal s;s.player=player;s.kind=kind;s.serial=serial;s.target=target;s.place=place;send(presence::Type::Signal,presence::encodeSignal(s));}
};
const char* Key="key-of-north-and-south";
struct Pair {
    Net net;Net::Server* north=nullptr;Net::Server* south=nullptr;
    Net::Peer *bea=nullptr,*nia=nullptr,*sam=nullptr,*carl=nullptr,*hid=nullptr,*ed=nullptr,*far=nullptr;
    uint64_t beaThere=0,carlThere=0,samThere=0;
    Pair(bool northSignals,bool southSignals){
        north=&net.server("north",0);south=&net.server("south",4000);net.link(*north,*south,Key);
        north->config.links.back().signals=northSignals;south->config.links.back().signals=southSignals;net.startAll();
        bea=&net.add(*north,7,"Bea",{0,0,0});nia=&net.add(*north,20,"Nia",{-5,0,0});
        // Sam has Bea's id on his own server; Hid is near but asks to be shown nobody; Ed is near, 80 m from Bea; Far is far.
        sam=&net.add(*south,7,"Sam",{10,0,0});carl=&net.add(*south,9,"Carl",{0,0,10});hid=&net.add(*south,11,"Hid",{5,0,5});hide(net,*hid);
        ed=&net.add(*south,13,"Ed",{0,0,80});far=&net.add(*south,12,"Far",{3000,0,0});
        net.run(3000);
        beaThere=south->relay->remoteId(0,7);carlThere=north->relay->remoteId(0,9);samThere=north->relay->remoteId(0,7);
        CHECK(north->relay->linkUp(0)&&south->relay->linkUp(0)&&beaThere&&carlThere&&samThere);
        CHECK(sam->sees(beaThere)&&carl->sees(beaThere)&&ed->sees(beaThere)&&!hid->sees(beaThere)&&!far->sees(beaThere)&&bea->sees(carlThere)&&bea->sees(samThere));
        net.clear();}
};
}

// Both sides say signals: a ping and likes each way, checked on both servers.
static void signalsAcross(){
    Pair p(true,true);auto& net=p.net;auto& south=*p.south;auto& north=*p.north;
    // Bea's ping: to Nia here as before; on the south to Sam, Carl and Ed (near and shown her), under her id there and with
    // her server's name; not to Hid (shown nobody) or Far (far away). Sam has her id on the south and is not its source.
    CHECK(p.bea->client->signal(bc::SignalKind::Ping,1,0,{3,0,4},p.bea->clock(net.now)));net.run(50);
    CHECK(signalled(*p.nia)==1&&signalled(*p.sam)==1&&signalled(*p.carl)==1&&signalled(*p.ed)==1&&signalled(*p.hid)==0&&signalled(*p.far)==0&&signalled(*p.bea)==0);
    {auto n=p.carl->client->takeSignals();CHECK(n.size()==1&&n[0].source==p.beaThere&&n[0].name=="Bea \xc2\xb7 north"&&n[0].kind==bc::SignalKind::Ping&&n[0].serial==1&&n[0].place[0]==3&&n[0].place[2]==4);}
    {auto n=p.sam->client->takeSignals();CHECK(n.size()==1&&n[0].source==p.beaThere);}
    CHECK(north.relay->linkStats(0).signalsOut==1&&south.relay->linkStats(0).signalsIn==1&&south.relay->linkStats(0).signalsSent==3);
    // Bea likes Sam (both id 7 on their own servers): Sam only, with the place the south has her at.
    net.run(600);net.clear();
    CHECK(p.bea->client->signal(bc::SignalKind::Like,2,p.samThere,{50,0,50},p.bea->clock(net.now)));net.run(50);
    CHECK(signalled(*p.sam)==1&&signalled(*p.carl)==0&&signalled(*p.nia)==0);
    {auto n=p.sam->client->takeSignals();CHECK(n.size()==1&&n[0].kind==bc::SignalKind::Like&&n[0].source==p.beaThere&&std::fabs(n[0].place[0])<0.5&&std::fabs(n[0].place[2])<0.5);}
    // Carl likes Bea back: north takes it from the south's player and gives it to Bea.
    net.run(600);net.clear();
    CHECK(p.carl->client->signal(bc::SignalKind::Like,3,p.beaThere,{0,0,10},p.carl->clock(net.now)));net.run(50);
    CHECK(signalled(*p.bea)==1&&signalled(*p.nia)==0);
    {auto n=p.bea->client->takeSignals();CHECK(n.size()==1&&n[0].kind==bc::SignalKind::Like&&n[0].source==p.carlThere&&n[0].name=="Carl \xc2\xb7 south");}
    // The north checks its own player: a like for a linked player 80 m from her goes nowhere (the south's Ed is held
    // there only while sent; he is near her and that is all the north may judge besides the reach).
    if(auto edThere=north.relay->remoteId(0,13)){
        net.run(600);net.clear();auto out=north.relay->linkStats(0).signalsOut;
        CHECK(p.bea->client->signal(bc::SignalKind::Like,4,edThere,{0,0,0},p.bea->clock(net.now)));net.run(50);
        CHECK(signalled(*p.ed)==0&&north.relay->linkStats(0).signalsOut==out);}
    // An Odradek scan stays on its own server: Nia near Bea gets it, nothing goes across the link (the link's SIGNAL has
    // no room for its marks).
    {net.run(600);net.clear();auto out=north.relay->linkStats(0).signalsOut;
     CHECK(p.bea->client->scan(5,{0,0,0},100,{},p.bea->clock(net.now)));net.run(50);
     CHECK(p.nia->client->takeScans().size()==1&&p.sam->client->takeScans().empty()&&p.carl->client->takeScans().empty()&&north.relay->linkStats(0).signalsOut==out);}
}

// The south checks everything again by its own rules, whatever the north sends with the link's key.
static void authority(){
    Pair p(true,true);auto& net=p.net;auto& south=*p.south;
    Forger f{net,*p.north,south,Key};
    auto& st=south.relay->linkStats(0);
    // A ping 400 m from where the south has Bea.
    net.run(600);net.clear();auto refused=st.signalsRefused;
    f.signal(7,bc::SignalKind::Ping,10,0,{400,0,0});net.run(20);
    CHECK(signalled(*p.carl)==0&&signalled(*p.sam)==0&&st.signalsRefused==refused+1);
    // A ping of a north player the south does not hold (and a south player's id is no north player's: Sam is 7 here,
    // and 7 from the north is Bea).
    net.run(600);net.clear();auto unknown=st.unknown;
    f.signal(4242,bc::SignalKind::Ping,11,0,{0,0,0});net.run(20);
    CHECK(signalled(*p.carl)==0&&st.unknown==unknown+1);
    f.signal(7,bc::SignalKind::Ping,12,0,{0,0,0});net.run(20);
    {auto n=p.carl->client->takeSignals();CHECK(n.size()==1&&n[0].source==p.beaThere);}
    // Likes the south does not give: for Hid (not shown her), Ed (80 m from her), Far (far), a player it does not have,
    // and for a linked player (its own copy of Bea).
    refused=st.signalsRefused;net.clear();
    for(uint64_t target:{uint64_t(11),uint64_t(13),uint64_t(12),uint64_t(999),p.beaThere}){net.run(600);f.signal(7,bc::SignalKind::Like,uint32_t(20+target%100),target,{0,0,0});net.run(20);}
    CHECK(signalled(*p.hid)==0&&signalled(*p.ed)==0&&signalled(*p.far)==0&&st.signalsRefused==refused+5);
    // A like for Carl goes, with the south's place of Bea, not the one the north wrote.
    net.run(600);net.clear();f.signal(7,bc::SignalKind::Like,30,9,{40,0,40});net.run(20);
    {auto n=p.carl->client->takeSignals();CHECK(n.size()==1&&n[0].kind==bc::SignalKind::Like&&std::fabs(n[0].place[0])<0.5&&std::fabs(n[0].place[2])<0.5);}
    // The south's own rate for a linked player: within 500 ms of the last one taken, refused; at most 20 in a minute.
    net.run(600);net.clear();refused=st.signalsRefused;
    f.signal(7,bc::SignalKind::Ping,40,0,{0,0,0});net.now+=100;f.signal(7,bc::SignalKind::Ping,41,0,{0,0,0});net.run(20);
    CHECK(signalled(*p.carl)==1&&st.signalsRefused==refused+1);
    for(unsigned i=0;i<30;++i){net.run(500);f.signal(7,bc::SignalKind::Ping,50+i,0,{0,0,0});}net.run(20);
    CHECK(signalled(*p.carl)<=bc::SignalsPerMinute);
}

// Nothing crosses unless both sides' link says signals: neither side sends for the other, nor takes what comes.
static void optIn(){
    {Pair p(false,true);auto& net=p.net;
        CHECK(p.bea->client->signal(bc::SignalKind::Ping,1,0,{0,0,0},p.bea->clock(net.now)));net.run(50);
        CHECK(signalled(*p.nia)==1&&signalled(*p.carl)==0&&signalled(*p.sam)==0&&p.north->relay->linkStats(0).signalsOut==0);
        net.run(600);net.clear();CHECK(p.bea->client->signal(bc::SignalKind::Like,2,p.carlThere,{0,0,0},p.bea->clock(net.now)));net.run(50);
        CHECK(signalled(*p.carl)==0&&p.north->relay->linkStats(0).signalsOut==0);}
    {Pair p(true,false);auto& net=p.net;
        CHECK(p.bea->client->signal(bc::SignalKind::Ping,1,0,{0,0,0},p.bea->clock(net.now)));net.run(50);
        CHECK(signalled(*p.carl)==0&&signalled(*p.sam)==0&&p.south->relay->linkStats(0).signalsRefused==1);
        // And the south, which says no, sends nothing of its own players' either.
        net.run(600);net.clear();CHECK(p.carl->client->signal(bc::SignalKind::Ping,2,0,{0,0,10},p.carl->clock(net.now)));net.run(50);
        CHECK(signalled(*p.bea)==0&&p.south->relay->linkStats(0).signalsOut==0);}
}

// The link's SIGNAL body: a like whose target has the sender's id (two servers) is valid; anything malformed is not.
static void body(){
    bc::Signal s;s.player=7;s.kind=bc::SignalKind::Like;s.serial=5;s.target=7;s.place={1.25,-2,3};
    auto b=presence::encodeSignal(s);CHECK(b.size()==presence::SignalBody);
    bc::Signal t;CHECK(presence::parse(b.data(),b.size(),t)&&t.player==7&&t.target==7&&t.serial==5&&t.place[0]==1.25&&t.kind==bc::SignalKind::Like);
    auto bad=[&](size_t at,uint8_t v){auto c=b;c[at]=v;bc::Signal u;return !presence::parse(c.data(),c.size(),u);};
    CHECK(bad(8,0)&&bad(8,3)&&bad(9,1));   // the kind and the reserved bytes
    auto c=b;for(int i=0;i<8;++i)c[16+i]=0;CHECK(!presence::parse(c.data(),c.size(),t));   // a like without a target
    c=b;c[8]=1;CHECK(!presence::parse(c.data(),c.size(),t));                               // a ping with one
    CHECK(!presence::parse(b.data(),b.size()-1,t));
}

int main(){
    for(auto test:{body,signalsAcross,authority,optIn}){
        try{test();}catch(const std::exception& e){std::fprintf(stderr,"linked presence oracle: exception %s\n",e.what());++failures;}}
    if(failures)return 1;
    std::puts("linked pings and likes tests passed");return 0;
}
