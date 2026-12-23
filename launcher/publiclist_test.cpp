// The Public servers list without a window or a network (publiclist.h): the directory address, the list and its
// validation (checked against the directory's own `listing` on a corpus of rows), the ping and the order, the session
// built for a join and what it cannot change. `--socket DIRECTORY-PORT SERVER-PORT up|down` and `--place DIRECTORY-PORT REGION VERSION ID|none|dead` are the same path over real
// sockets against a running openstrand-directory and openstrand-server (test_publiclist.py). MUTANT_PUBLIST_* must fail here.
#include "publiclist.h"
#include "strand.h"
#include "../directory/protocol.h"
#include "../mod/config.h"
#include "../common/json.h"
#include <arpa/inet.h>
#include <algorithm>
#include <chrono>
#include <map>
#include <cstdio>
#include <cstdlib>
#include <netinet/in.h>
#include <sys/socket.h>
#include <thread>
#include <unistd.h>
#include "../common/test_support.h"
using namespace launcher;
namespace pl=launcher::publiclist;
template<class F> static bool throws(F f){try{f();}catch(const std::exception&){return true;}return false;}

static json::Value goodRow(const std::string& id="0123456789abcdef",const std::string& address="203.0.114.10",int port=49100) {
    json::Value r=json::Value::object();
    r.set("format",1);r.set("server_id",id);r.set("name","Example server");r.set("address",address);r.set("port",port);r.set("relay_port",port+1);
    r.set("prefix","public-group");r.set("region","Oceania");r.set("preset","public");r.set("version","v0.2.1");r.set("players",3);r.set("capacity",16);
    r.set("owner_key",std::string(64,'0'));r.set("last_seen",1000);r.set("expires_at",1180);
    return r;
}
static std::string listOf(const std::vector<json::Value>& rows,int64_t time=1000) {
    json::Value l=json::Value::object(),a=json::Value::array();
    l.set("format",1);l.set("time",time);for(auto& r:rows)a.push(r);l.set("servers",a);
    return l.dump();
}
static json::Value with(json::Value r,const std::string& key,json::Value v){r.set(key,std::move(v));return r;}
static bool accepts(const json::Value& row,bool loopback=false){pl::Options o;o.loopback=loopback;return pl::parseList(listOf({row}),o).servers.size()==1;}

static void addresses() {
    std::string why;
    CHECK(pl::directoryAddress("https://directory.example.org",why)=="https://directory.example.org"&&why.empty());
    CHECK(pl::directoryAddress("  http://203.0.114.5:8080/openstrand/ ",why)=="http://203.0.114.5:8080/openstrand");
    CHECK(pl::listUrl("https://d.example/x")=="https://d.example/x/v1/servers");
    for(auto bad:{"","   ","ftp://d.example","d.example","https://","https://user@d.example","https://user:pw@d.example","https://d.example?x=1","https://d.example/#f","https://d.example:0","https://d.example:65536","https://d.example:80a",
                  "https://d.example/a b","https://d.example/../x","https://d.example//x","https://-d.example","https://d..example","https://[::1]/","https://d.example\\x","http://d.example/%2e%2e"}) {
        std::string w;CHECK(pl::directoryAddress(bad,w).empty()&&!w.empty());
    }
    CHECK(pl::directoryAddress(std::string("https://")+std::string(300,'a'),why).empty());
    CHECK(pl::settingFromIni("[launcher]\nname=x\ndirectory=https://d.example\n[other]\ndirectory=nope\n")=="https://d.example");
    CHECK(pl::settingFromIni("[other]\ndirectory=nope\n").empty()&&pl::settingFromIni("").empty());
    auto pairs=pl::settingPairs("https://d.example");CHECK(pairs.size()==1&&pairs[0].first=="directory"&&pairs[0].second=="https://d.example");
}

static void lists() {
    auto list=pl::parseList(listOf({goodRow("0123456789abcdef"),goodRow("1123456789abcdef","203.0.114.11")}));
    CHECK(list.servers.size()==2&&list.total==2&&list.refused==0&&list.time==1000);
    auto& s=list.servers[0];
    CHECK(s.id=="0123456789abcdef"&&s.name=="Example server"&&s.address=="203.0.114.10"&&s.port==49100&&s.relayPort==49101&&s.prefix=="public-group"&&s.region=="Oceania"&&
          s.preset=="public"&&s.version=="v0.2.1"&&s.players==3&&s.capacity==16&&s.expiresAt==1180&&!s.reached&&s.pingMs==-1);
    // Additional fields of the answer and of a row are ignored; a repeated key makes the row invalid.
    auto extra=goodRow();extra.set("future","x");
    json::Value l=json::parse(listOf({extra}));l.set("note","x");
    CHECK(pl::parseList(l.dump()).servers.size()==1);
    CHECK(pl::parseList("{\"format\":1,\"time\":1000,\"servers\":[{\"format\":1,\"format\":1}]}").servers.empty());
    // Whole-list refusals.
    for(auto bad:{"","not json","[]","{}","{\"format\":2,\"time\":1,\"servers\":[]}","{\"format\":\"1\",\"time\":1,\"servers\":[]}","{\"format\":1,\"time\":1}","{\"format\":1,\"servers\":[]}","{\"format\":1,\"time\":1,\"servers\":{}}"})
        CHECK(throws([&]{pl::parseList(bad);}));
    CHECK(pl::parseList("{\"format\":1,\"time\":1,\"servers\":[]}").servers.empty());
    CHECK(throws([&]{pl::parseList(std::string(pl::MaxBytes+1,' '));}));
    { std::vector<json::Value> many;for(size_t i=0;i<pl::MaxRows+1;++i)many.push_back(goodRow());
      CHECK(throws([&]{pl::parseList(listOf(many));})); }
    // Rows the directory would not have accepted are dropped, the others kept.
    auto mixed=pl::parseList(listOf({with(goodRow("aaaaaaaaaaaaaaaa"),"address","10.0.0.5"),goodRow("bbbbbbbbbbbbbbbb","203.0.114.20"),json::Value(5),json::Value::object(),with(goodRow("cccccccccccccccc"),"name","bad\nname")}));
    CHECK(mixed.servers.size()==1&&mixed.servers[0].id=="bbbbbbbbbbbbbbbb"&&mixed.refused==4&&mixed.total==5);
    // Rows without the list's own fields (the directory's heartbeat shape) are not list rows.
    for(auto key:{"owner_key","last_seen","expires_at","format","players"}){auto r=goodRow();r.erase(key);CHECK(!accepts(r));}
    CHECK(!accepts(with(goodRow(),"owner_key",std::string(63,'0')))&&!accepts(with(goodRow(),"owner_key",std::string(64,'g'))));
    // Expired rows (at or before the directory's clock) and repeated servers.
    CHECK(pl::parseList(listOf({with(goodRow(),"expires_at",1000)})).servers.empty());
    CHECK(pl::parseList(listOf({with(goodRow(),"expires_at",999)})).servers.empty());
    CHECK(pl::parseList(listOf({with(goodRow(),"expires_at",1001)})).servers.size()==1);
    auto dup=pl::parseList(listOf({goodRow(),goodRow(),with(goodRow(),"owner_key",std::string(64,'1')),goodRow("2123456789abcdef")}));   // same id twice, then the same place
    CHECK(dup.servers.size()==1);
    CHECK(pl::parseList(listOf({goodRow("0123456789abcdef","203.0.114.10",49100),goodRow("2123456789abcdef","203.0.114.10",49300)})).servers.size()==2);
    // Loopback only when the caller says so.
    CHECK(!accepts(with(goodRow(),"address","127.0.0.1"))&&accepts(with(goodRow(),"address","127.0.0.1"),true));
}

// The directory's own check of a heartbeat is the oracle for the launcher's row check.
static void corpus() {
    using V=json::Value;
    auto many=[](size_t n,char c){return std::string(n,c);};
    std::vector<std::pair<std::string,std::vector<V>>> variants={
        {"format",{V(0),V(1),V(2),V("1"),V(true),V()}},
        {"server_id",{V(""),V("xyz"),V(many(15,'a')),V(many(17,'a')),V(many(16,'g')),V("0123456789ABCDEF"),V(7)}},
        {"name",{V(""),V(many(64,'a')),V(many(65,'a')),V("a\nb"),V("a\x7f"),V("tab\t"),V("caf\xc3\xa9"),V("\xf0\x9f\x98\x80"),V("\xc3("),V("\xc0\x80"),V("\xed\xa0\x80"),V("\xf4\x90\x80\x80"),V("\xe2\x82"),V(5)}},
        {"address",{V(""),V("1.2.3"),V("01.2.3.4"),V("1.2.3.4.5"),V("10.0.0.1"),V("127.0.0.1"),V("127.255.255.254"),V("192.168.1.1"),V("8.8.8.8"),V("224.0.0.1"),V("239.1.1.1"),V("100.64.0.1"),V("100.128.0.1"),V("169.254.1.1"),
                     V("172.15.0.1"),V("172.16.0.1"),V("172.31.0.1"),V("172.32.0.1"),V("192.0.0.1"),V("192.0.2.1"),V("192.0.3.1"),V("198.17.0.1"),V("198.18.0.1"),V("198.19.0.1"),V("198.20.0.1"),V("198.51.100.5"),V("198.51.101.5"),
                     V("203.0.113.5"),V("203.0.112.5"),V("203.0.114.5"),V("0.1.2.3"),V("256.1.1.1"),V("a.b.c.d"),V("8.8.8.8 "),V("example.org"),V("::1"),V(5)}},
        {"port",{V(0),V(1),V(65535),V(65536),V(-1),V("1"),V(1.5)}},
        {"relay_port",{V(0),V(1),V(65535),V(65536),V(-1),V("1")}},
        {"prefix",{V(""),V(many(64,'a')),V(many(65,'a')),V("a b"),V("a/b"),V("\xc3\xa4"),V("ok-_1"),V("w..x"),V(5)}},
        {"region",{V(""),V(many(32,'a')),V(many(33,'a')),V("a\nb"),V("Asia-Pacific")}},
        {"preset",{V("friends"),V("solo"),V("public"),V("other"),V(""),V("Public"),V(3)}},
        {"version",{V(""),V(many(64,'a')),V(many(65,'a')),V("v1\n")}},
        {"players",{V(-1),V(0),V(16),V(17),V("3")}},
        {"capacity",{V(0),V(1),V(3),V(4096),V(4097),V(-1)}},
    };
    size_t checked=0;
    for(bool loopback:{false,true})for(auto& variant:variants)for(auto& value:variant.second) {
        auto row=with(goodRow(),variant.first,value);
        json::Value heartbeat=json::Value::object();
        for(auto& m:row.members())if(m.first!="owner_key"&&m.first!="last_seen"&&m.first!="expires_at")heartbeat.set(m.first,m.second);
        bool theirs=directory::listing(heartbeat,loopback),ours=accepts(row,loopback);
        if(theirs!=ours)std::fprintf(stderr,"  differs on %s, variant %zu (loopback %d): directory %d, launcher %d\n",variant.first.c_str(),checked,loopback,theirs,ours);
        CHECK(theirs==ours);++checked;
    }
    CHECK(checked>150);
    for(bool loopback:{false,true})CHECK(pl::publicAddress("127.0.0.1",loopback)==loopback&&directory::ipv4("8.8.8.8")&&pl::publicAddress("8.8.8.8",loopback));
}

struct Net {
    std::string url,body;int status=200;bool down=false;int calls=0;
    pl::Fetch fetch(){return [this](const std::string& u,size_t,int& s,std::string& b){++calls;url=u;if(down)return false;s=status;b=body;return true;};}
};
static void fetching() {
    Net net;net.body=listOf({goodRow()});
    auto list=pl::fetchList(net.fetch(),"https://dir.example/api/");
    CHECK(net.url=="https://dir.example/api/v1/servers"&&list.servers.size()==1&&net.calls==1);
    CHECK(throws([&]{pl::fetchList(net.fetch(),"");})&&net.calls==1);                    // no setting: nothing is asked
    CHECK(throws([&]{pl::fetchList(net.fetch(),"https://user@dir.example");})&&net.calls==1);
    CHECK(throws([&]{net.status=404;pl::fetchList(net.fetch(),"https://dir.example");}));
    net.status=200;net.down=true;CHECK(throws([&]{pl::fetchList(net.fetch(),"https://dir.example");}));
    net.down=false;net.body="<html>";CHECK(throws([&]{pl::fetchList(net.fetch(),"https://dir.example");}));
    try{pl::fetchList(net.fetch(),"");}catch(const std::exception& e){CHECK(std::string(e.what()).find("directory")!=std::string::npos);}
}

static void pinging() {
    int64_t now=0;pl::Clock clock=[&]{return now;};
    std::map<std::string,std::pair<int,std::string>> answers;   // id -> (ms, id the server names)
    pl::Probe probe=[&](const pl::Server& s,std::string& id){auto it=answers.find(s.id);if(it==answers.end())return false;now+=it->second.first;id=it->second.second;return true;};
    auto servers=pl::parseList(listOf({goodRow("aaaaaaaaaaaaaaaa","203.0.114.1"),goodRow("bbbbbbbbbbbbbbbb","203.0.114.2"),goodRow("cccccccccccccccc","203.0.114.3"),goodRow("dddddddddddddddd","203.0.114.4"),goodRow("eeeeeeeeeeeeeeee","203.0.114.5")})).servers;
    servers[0].name="Alpha";servers[1].name="Bravo";servers[2].name="Charlie";servers[3].name="Delta";servers[4].name="Echo";
    answers["aaaaaaaaaaaaaaaa"]={80,"aaaaaaaaaaaaaaaa"};
    answers["bbbbbbbbbbbbbbbb"]={20,"bbbbbbbbbbbbbbbb"};
    answers["cccccccccccccccc"]={5,"zzzzzzzzzzzzzzzz"};          // answers as another server
    answers["eeeeeeeeeeeeeeee"]={80,"eeeeeeeeeeeeeeee"};
    CHECK(pl::pingAll(servers,probe,clock)==0);
    CHECK(servers[0].reached&&servers[0].pingMs==80&&servers[1].reached&&servers[1].pingMs==20);
    CHECK(!servers[2].reached&&servers[2].pingMs==-1);          // a wrong id is no answer
    CHECK(!servers[3].reached);                                  // silence
    pl::order(servers);
    CHECK(servers[0].name=="Bravo"&&servers[1].name=="Alpha"&&servers[2].name=="Echo"&&servers[3].name=="Charlie"&&servers[4].name=="Delta");   // ping, tie by name, then the silent by name
    pl::Server fast=servers[0];answers[fast.id]={0,fast.id};pl::ping(fast,probe,clock);CHECK(fast.reached&&fast.pingMs==1);          // never 0
    answers[fast.id]={60000,fast.id};pl::ping(fast,probe,clock);CHECK(fast.reached&&fast.pingMs==pl::MaxPingMs);
    // At most MaxPinged servers are asked.
    std::vector<json::Value> rows;for(unsigned i=0;i<pl::MaxPinged+10;++i){char id[17];std::snprintf(id,sizeof id,"%016x",i+1);rows.push_back(goodRow(id,"203.0.114."+std::to_string(i%200+1),49100+int(i)));}
    auto big=pl::parseList(listOf(rows)).servers;int asked=0;
    CHECK(big.size()==pl::MaxPinged+10);
    CHECK(pl::pingAll(big,[&](const pl::Server&,std::string&){++asked;return false;},clock)==10&&big.size()==pl::MaxPinged&&asked==int(pl::MaxPinged));
    CHECK(pl::rowText(servers[0])=="Bravo | Oceania | 3/16 | public | v0.2.1 | 20 ms"&&pl::rowText(servers[4]).find("no answer")!=std::string::npos);
}

// The quick join: the question asked of the directory, its untrusted answer, and what is done with the one server.
static std::string placeOf(const json::Value& server,const std::string& region="Oceania",int64_t time=1000,int format=1) {
    json::Value v=json::Value::object();v.set("format",format);v.set("time",time);v.set("region",region);v.set("server",server);return v.dump();
}
static void placing() {
    // The URL: both values percent-encoded, nothing else asked.
    CHECK(pl::placeUrl("https://d.example/x","Oceania","v0.2.1")=="https://d.example/x/v1/place?region=Oceania&version=v0.2.1");
    CHECK(pl::placeUrl("https://d.example","Asia Pacific","v1")=="https://d.example/v1/place?region=Asia%20Pacific&version=v1");
    CHECK(pl::placeUrl("https://d.example","Caf\xc3\xa9","1")=="https://d.example/v1/place?region=Caf%C3%A9&version=1");
    CHECK(pl::placeUrl("https://d.example","a&version=x#b=c","v1")=="https://d.example/v1/place?region=a%26version%3Dx%23b%3Dc&version=v1");
    CHECK(pl::placeUrl("https://d.example","r","0.1.0-dev_~")=="https://d.example/v1/place?region=r&version=0.1.0-dev_~");
    for(auto bad:{std::string(),std::string(33,'a'),std::string("a\nb"),std::string("a\x7f"),std::string("\xc3(")})CHECK(throws([&]{pl::placeUrl("https://d.example",bad,"v1");}));
    CHECK(pl::placeUrl("https://d.example",std::string(32,'a'),std::string(64,'v')).size()>0);
    CHECK(throws([&]{pl::placeUrl("https://d.example","r","");})&&throws([&]{pl::placeUrl("https://d.example","r",std::string(65,'v'));})&&throws([&]{pl::placeUrl("https://d.example","r","v\n");}));

    // Regions: each once, sorted, capped; the quick join starts on the player's own, else the nearest that answered.
    auto in=[](const std::string& region,const std::string& id){auto r=goodRow(id,"203.0.114."+std::to_string(id[0]%100+1));r.set("region",region);return r;};
    auto list=pl::parseList(listOf({in("Oceania","1123456789abcdef"),in("Europe","2123456789abcdef"),in("Oceania","3123456789abcdef"),in("Asia","4123456789abcdef")})).servers;
    auto names=pl::regions(list);
    CHECK(names==std::vector<std::string>({"Asia","Europe","Oceania"})&&pl::regions({}).empty());
    { std::vector<pl::Server> many;for(size_t i=0;i<pl::MaxRegions+5;++i){pl::Server s;s.region="r"+std::to_string(1000+i);many.push_back(s);}
      CHECK(pl::regions(many).size()==pl::MaxRegions); }
    std::vector<pl::Server> ordered=list;                       // as `order` leaves them: reached first
    ordered[0].reached=false;ordered[1].reached=true;ordered[2].reached=true;ordered[3].reached=false;   // the first listed one did not answer
    CHECK(pl::defaultRegion(ordered,names,"Asia")=="Asia"&&pl::defaultRegion(ordered,names,"")=="Europe"&&pl::defaultRegion(ordered,names,"Nowhere")=="Europe");
    for(auto& s:ordered)s.reached=false;
    CHECK(pl::defaultRegion(ordered,names,"")=="Asia"&&pl::defaultRegion({},{},"x").empty()&&pl::defaultRegion({},names,"")=="Asia");

    // The answer: a listing row of the region and version asked for, live, valid; or null.
    auto good=goodRow();                                          // Oceania, v0.2.1, expires 1180
    auto p=pl::parsePlace(placeOf(good),"Oceania","v0.2.1");
    CHECK(p.found&&p.time==1000&&p.server.id=="0123456789abcdef"&&p.server.address=="203.0.114.10"&&p.server.port==49100&&p.server.relayPort==49101&&p.server.prefix=="public-group"&&!p.server.reached);
    CHECK(!pl::parsePlace(placeOf(json::Value()),"Oceania","v0.2.1").found);
    { json::Value extra=json::parse(placeOf(good));extra.set("note","x");CHECK(pl::parsePlace(extra.dump(),"Oceania","v0.2.1").found); }
    auto refuses=[&](const std::string& body,const std::string& region="Oceania",const std::string& version="v0.2.1"){return throws([&]{pl::parsePlace(body,region,version);});};
    CHECK(refuses(placeOf(good,"Europe")));                                              // the answer is for another region
    CHECK(refuses(placeOf(with(good,"region","Europe"))));                               // a server of another region
    CHECK(refuses(placeOf(with(good,"version","v0.2.0"))));                              // a server of another version
    CHECK(refuses(placeOf(good),"Oceania","v0.3.0")&&refuses(placeOf(good),"Europe","v0.2.1"));
    CHECK(refuses(placeOf(with(good,"expires_at",1000)))&&refuses(placeOf(with(good,"expires_at",5))));   // expired at the directory's clock
    CHECK(!refuses(placeOf(with(good,"expires_at",1001))));
    CHECK(refuses(placeOf(with(good,"address","10.0.0.5")))&&refuses(placeOf(with(good,"address","127.0.0.1")))&&refuses(placeOf(with(good,"address","localhost"))));
    CHECK(refuses(placeOf(with(good,"port",0)))&&refuses(placeOf(with(good,"name","a\nb")))&&refuses(placeOf(with(good,"preset","other")))&&refuses(placeOf(with(good,"prefix","a b"))));
    { auto r=good;r.erase("owner_key");CHECK(refuses(placeOf(r))); }
    CHECK(refuses(placeOf(json::Value(5)))&&refuses(placeOf(json::Value("x")))&&refuses(placeOf(json::Value::array())));
    CHECK(refuses(placeOf(good,"Oceania",1000,2))&&refuses("")&&refuses("not json")&&refuses("[]")&&refuses("{}"));
    CHECK(refuses("{\"format\":1,\"time\":1000,\"region\":\"Oceania\"}")&&refuses("{\"format\":1,\"region\":\"Oceania\",\"server\":null}")&&refuses("{\"format\":1,\"time\":1000,\"server\":null}"));
    CHECK(refuses(std::string(pl::MaxPlaceBytes+1,' ')));
    { pl::Options o;o.loopback=true;CHECK(pl::parsePlace(placeOf(with(good,"address","127.0.0.1")),"Oceania","v0.2.1",o).found); }

    // The whole quick join against stand-ins for the network and the server.
    Net net;net.body=placeOf(good);int64_t now=0;pl::Clock clock=[&]{return now;};
    std::string answers="0123456789abcdef";int pings=0;
    pl::Probe probe=[&](const pl::Server&,std::string& id){++pings;now+=40;id=answers;return !answers.empty();};
    auto server=pl::quickPlace(net.fetch(),probe,clock,"https://dir.example/api/","Oceania","v0.2.1");
    CHECK(net.url=="https://dir.example/api/v1/place?region=Oceania&version=v0.2.1"&&server.reached&&server.pingMs==40&&server.id=="0123456789abcdef"&&pings==1&&net.calls==1);
    { Session mine;mine.name="Porter";mine.playerId=7;auto s=pl::join(server,mine);CHECK(s.server=="203.0.114.10"&&s.listed.on&&s.listed.port==49100&&s.listed.prefix=="public-group"&&s.name=="Porter"); }
    CHECK(throws([&]{pl::quickPlace(net.fetch(),probe,clock,"","Oceania","v0.2.1");})&&net.calls==1);    // no address: nothing is asked
    CHECK(throws([&]{pl::quickPlace(net.fetch(),probe,clock,"https://dir.example","","v0.2.1");})&&net.calls==1);   // no region: nothing is asked
    answers="";CHECK(throws([&]{pl::quickPlace(net.fetch(),probe,clock,"https://dir.example","Oceania","v0.2.1");}));   // the placed server does not answer
    answers="ffffffffffffffff";CHECK(throws([&]{pl::quickPlace(net.fetch(),probe,clock,"https://dir.example","Oceania","v0.2.1");}));   // another server answers there
    answers="0123456789abcdef";
    { auto full=with(good,"players",16);net.body=placeOf(full);CHECK(throws([&]{pl::quickPlace(net.fetch(),probe,clock,"https://dir.example","Oceania","v0.2.1");})); }
    net.body=placeOf(json::Value());
    try{pl::quickPlace(net.fetch(),probe,clock,"https://dir.example","Oceania","v0.2.1");CHECK(false);}catch(const std::exception& e){CHECK(std::string(e.what()).find("Oceania")!=std::string::npos);}
    net.body=placeOf(good);pings=0;
    net.status=500;CHECK(throws([&]{pl::quickPlace(net.fetch(),probe,clock,"https://dir.example","Oceania","v0.2.1");})&&pings==0);
    net.status=200;net.down=true;CHECK(throws([&]{pl::quickPlace(net.fetch(),probe,clock,"https://dir.example","Oceania","v0.2.1");})&&pings==0);
    net.down=false;net.body=placeOf(with(good,"region","Europe"));CHECK(throws([&]{pl::quickPlace(net.fetch(),probe,clock,"https://dir.example","Oceania","v0.2.1");})&&pings==0);   // refused before any ping
}

static void joining() {
    auto parsed=pl::parseList(listOf({goodRow()})).servers;auto server=parsed[0];
    Session mine;mine.name="Porter One";mine.colour="red";mine.port=49003;mine.playerId=4242;mine.policy="public";mine.buildReceived=false;mine.testMode=true;mine.othersDrawn=7;
    CHECK(throws([&]{pl::join(server,mine);}));                    // not pinged
    server.reached=true;server.pingMs=30;
    auto s=pl::join(server,mine);
    CHECK(s.group==Group::Join&&s.server=="203.0.114.10"&&s.listed.on&&s.listed.port==49100&&s.listed.relayPort==49101&&s.listed.prefix=="public-group");
    CHECK(s.secret==0x01234567u&&worldPort(s)==49100&&relayPort(s)==49101&&worldPrefix(s)=="public-group"&&relayAddress(s)=="203.0.114.10:49101"&&networkPeers(s)=="203.0.114.10");
    // The listing sets the server and nothing else.
    CHECK(s.name==mine.name&&s.colour==mine.colour&&s.port==mine.port&&s.playerId==mine.playerId&&s.policy==mine.policy&&s.buildReceived==mine.buildReceived&&s.testMode==mine.testMode&&
          s.othersDrawn==mine.othersDrawn&&s.ownerKey.empty()&&s.signInTicket.empty()&&s.relayToken.empty()&&s.noticeToken.empty()&&s.jobToken.empty()&&!s.serverTestMode&&!s.serverFreeBuild);
    auto c=mod::parseConfig(config(s));
    CHECK(c.relay=="203.0.114.10:49101"&&c.relayKey=="public-group"&&c.onlineServer=="http://203.0.114.10:49100/public-group/auth/ds"&&c.server=="203.0.114.10"&&c.nickname=="Porter One"&&c.playerId==4242&&c.session==s.secret);
    // A server without a prefix: the path has no empty part, and the relay key comes from its token.
    auto bare=server;bare.prefix.clear();
    auto b=pl::join(bare,mine);CHECK(worldAddress(b)=="http://203.0.114.10:49100/auth/ds"&&strand::target(b,1).prefix.empty());
    b.relayToken="token123";CHECK(mod::parseConfig(config(b)).relayKey=="token123");
    // Refusals: unreachable, full, not a public address, odd fields.
    auto unreached=server;unreached.reached=false;CHECK(throws([&]{pl::join(unreached,mine);})&&!pl::cannotJoin(unreached).empty());
    auto full=server;full.players=full.capacity;CHECK(throws([&]{pl::join(full,mine);})&&!pl::cannotJoin(full).empty());
    CHECK(pl::cannotJoin(server).empty());
    for(auto address:{"10.1.2.3","127.0.0.1","192.168.0.9","localhost",""}){auto x=server;x.address=address;CHECK(throws([&]{pl::join(x,mine);}));}
    {pl::Options o;o.loopback=true;auto x=server;x.address="127.0.0.1";CHECK(pl::join(x,mine,o).server=="127.0.0.1");}
    {auto x=server;x.port=0;CHECK(throws([&]{pl::join(x,mine);}));x=server;x.relayPort=70000;CHECK(throws([&]{pl::join(x,mine);}));x=server;x.prefix="a b";CHECK(throws([&]{pl::join(x,mine);}));x=server;x.id="zz";CHECK(throws([&]{pl::join(x,mine);}));}
    // A player without a number of his own cannot be joined under anyone's.
    {auto m=mine;m.playerId=0;CHECK(throws([&]{pl::join(server,m);}));}
    // The group invite's own path is unchanged by the listing fields.
    Session host;host.secret=77;host.port=49002;host.group=Group::Host;CHECK(worldPort(host)==49102&&relayPort(host)==49102&&worldPrefix(host)=="w77"&&worldAddress(host).find("/w77/auth/ds")!=std::string::npos);
}

// A server that answers and then drips, and one that sends too much.
static int listenOnLoopback(unsigned& port) {
    int fd=socket(AF_INET,SOCK_STREAM,0);sockaddr_in a{};a.sin_family=AF_INET;a.sin_addr.s_addr=htonl(INADDR_LOOPBACK);
    if(bind(fd,reinterpret_cast<sockaddr*>(&a),sizeof a)!=0||listen(fd,4)!=0)return -1;
    socklen_t n=sizeof a;getsockname(fd,reinterpret_cast<sockaddr*>(&a),&n);port=ntohs(a.sin_port);return fd;
}
static void hostileServers() {
    pl::Clock real=[]{return int64_t(std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count());};
    pl::Server s=pl::parseList(listOf({with(goodRow(),"address","127.0.0.1")}),pl::Options{true}).servers[0];
    {   // drips one byte at a time for up to 8 seconds, under the 64 KB cap: only the deadline stops it (a longer length is refused at once)
        unsigned port=0;int fd=listenOnLoopback(port);CHECK(fd>=0);s.port=port;
        std::thread t([fd]{int c=accept(fd,nullptr,nullptr);if(c<0)return;const char head[]="HTTP/1.1 200 OK\r\nContent-Length: 60000\r\n\r\n";send(c,head,sizeof head-1,MSG_NOSIGNAL);
            for(int i=0;i<40;++i){if(send(c,"{",1,MSG_NOSIGNAL)<0)break;usleep(200*1000);}close(c);});
        auto before=real();pl::ping(s,pl::policyProbe(400),real);auto took=real()-before;
        CHECK(!s.reached&&took<4000);
        shutdown(fd,SHUT_RDWR);close(fd);t.join();
    }
    {   // an answer far larger than a rules document
        unsigned port=0;int fd=listenOnLoopback(port);CHECK(fd>=0);s.port=port;
        std::thread t([fd]{int c=accept(fd,nullptr,nullptr);if(c<0)return;std::string body(200*1024,'x');auto text="HTTP/1.1 200 OK\r\nContent-Length: "+std::to_string(body.size())+"\r\n\r\n"+body;
            size_t at=0;while(at<text.size()){auto n=send(c,text.data()+at,text.size()-at,MSG_NOSIGNAL);if(n<=0)break;at+=size_t(n);}close(c);});
        pl::ping(s,pl::policyProbe(1000),real);CHECK(!s.reached);
        shutdown(fd,SHUT_RDWR);close(fd);t.join();
    }
    {   // nothing listening
        unsigned port=0;int fd=listenOnLoopback(port);close(fd);s.port=port;pl::ping(s,pl::policyProbe(400),real);CHECK(!s.reached);
    }
}

// The same path over real sockets: a running directory and servers that publish to it.
static bool socketGet(const std::string& url,size_t,int& status,std::string& body) {
    // http://127.0.0.1:PORT/PATH
    auto colon=url.find(':',7);auto slash=url.find('/',colon);
    strand::Target t;t.address=url.substr(7,colon-7);t.port=unsigned(std::stoul(url.substr(colon+1,slash-colon-1)));
    strand::Http h;if(!strand::call(t,strand::transport(t,3000),"GET",url.substr(slash),"",h))return false;
    status=h.status;body=h.body;return true;
}
static pl::Clock realClock(){return []{return int64_t(std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count());};}
static int socketRun(unsigned directoryPort,unsigned serverPort,bool up) {
    pl::Options dev;dev.loopback=true;
    std::string setting="http://127.0.0.1:"+std::to_string(directoryPort);
    auto list=pl::fetchList(socketGet,setting,dev);
    CHECK(!list.servers.empty()&&list.refused==0);
    const pl::Server* mine_=nullptr;for(auto& s:list.servers)if(s.port==serverPort)mine_=&s;
    CHECK(mine_!=nullptr);
    if(!mine_)return 1;
    CHECK(mine_->address=="127.0.0.1"&&mine_->relayPort==serverPort&&mine_->prefix=="published"&&mine_->version=="test-build"&&mine_->preset=="public"&&mine_->players==0&&mine_->capacity>0);
    CHECK(!up||(mine_->name=="Socket test"&&mine_->region=="Test"));
    CHECK(pl::fetchList(socketGet,setting).servers.empty()&&pl::fetchList(socketGet,setting).refused==list.servers.size());   // without the development option a loopback address is not listed
    auto servers=list.servers;pl::pingAll(servers,pl::policyProbe(),realClock());pl::order(servers);
    const pl::Server* ours=nullptr;for(auto& s:servers)if(s.port==serverPort)ours=&s;
    Session mine;mine.name="Socket porter";mine.playerId=99;
    if(up) {
        CHECK(ours->reached&&ours->pingMs>=1&&ours->pingMs<2000&&pl::cannotJoin(*ours).empty());
        auto session=pl::join(*ours,mine,dev);
        auto c=mod::parseConfig(config(session));
        CHECK(c.relay=="127.0.0.1:"+std::to_string(serverPort)&&c.relayKey=="published"&&c.onlineServer=="http://127.0.0.1:"+std::to_string(serverPort)+"/published/k/p99/auth/ds");   // a joiner on the server's own PC is named by his number
        // The real server takes the join the launcher built: its rules answer on the address the game is given.
        strand::Target t=strand::target(session,1);strand::Policy rules;
        CHECK(strand::fetchPolicy(t,strand::transport(t),rules)==strand::Fetch::Ok&&rules.server==ours->id&&rules.keys());
    } else {
        CHECK(!ours->reached&&throws([&]{pl::join(*ours,mine,dev);}));
    }
    return failures?1:0;
}
// A quick join against the running directory: `expect` is the id of the server the directory must place (the test
// computes it from the rule: least full, then the lowest id), "none" when the region has no free place for the version,
// "dead" when it places a server that has stopped (its listing is still there) and the launcher must not join it.
static int placeRun(unsigned directoryPort,const std::string& region,const std::string& version,const std::string& expect) {
    pl::Options dev;dev.loopback=true;
    std::string setting="http://127.0.0.1:"+std::to_string(directoryPort);
    auto list=pl::fetchList(socketGet,setting,dev);
    auto names=pl::regions(list.servers);
    CHECK(std::find(names.begin(),names.end(),"Test")!=names.end()&&std::find(names.begin(),names.end(),"Elsewhere")!=names.end());
    Session mine;mine.name="Socket porter";mine.playerId=99;
    if(expect=="none"||expect=="dead") {
        try{pl::quickPlace(socketGet,pl::policyProbe(),realClock(),setting,region,version,dev);CHECK(false);}
        catch(const std::exception& e){std::string what=e.what();CHECK(expect=="none"?what.find("free place")!=std::string::npos:what.find("did not answer")!=std::string::npos);}
        return failures?1:0;
    }
    auto server=pl::quickPlace(socketGet,pl::policyProbe(),realClock(),setting,region,version,dev);
    CHECK(server.id==expect&&server.region==region&&server.reached&&server.pingMs>=1);
    auto session=pl::join(server,mine,dev);
    CHECK(session.server=="127.0.0.1"&&session.listed.on&&session.listed.port==server.port&&session.listed.relayPort==server.relayPort&&session.listed.prefix=="published");
    strand::Target t=strand::target(session,1);strand::Policy rules;   // the server that answers at the joined address is the placed one
    CHECK(strand::fetchPolicy(t,strand::transport(t),rules)==strand::Fetch::Ok&&rules.server==expect);
    return failures?1:0;
}

// The main server, and links to its jobs.
static void mainServerTest(){
    CHECK(!launcher::publiclist::useMain("127.0.0.1:1")&&!launcher::publiclist::useMain("127.0.0.1:x:open:0123456789abcdef"));
    namespace pl=launcher::publiclist;const auto s=pl::mainServer();
    CHECK(pl::publicAddress(s.address)&&s.id.size()==16&&!s.prefix.empty()&&!s.reached);
    const auto body=[&](const std::string& id,const std::string& identity,int online){return "{\"format\":1,\"server\":\""+id+"\",\"preset\":\"public\",\"time\":5,\"players\":{\"count\":9,\"limit\":10},"+(online<0?std::string():"\"online\":{\"count\":"+std::to_string(online)+",\"names\":[]},")
        +"\"settings\":[{\"key\":\"identity\",\"value\":\""+identity+"\",\"preset\":\"keys\",\"text\":\"x\"},{\"key\":\"offer_builds\",\"value\":\"yes\",\"preset\":\"yes\",\"text\":\"x\"},{\"key\":\"offer_old\",\"value\":\"no\",\"preset\":\"no\",\"text\":\"x\"},{\"key\":\"open_play\",\"value\":\"on\",\"preset\":\"off\",\"text\":\"x\"}]}";};
    auto m=pl::readMain(s,body(s.id,"keys",3),24);CHECK(m.why.empty()&&m.openPlay&&m.online==3&&pl::mainLine(m)=="3 playing now, 24 ms"&&pl::cannotJoin(m.server).empty());
    CHECK(pl::mainLine(pl::readMain(s,body(s.id,"keys",0),24)).find("Be the first")!=std::string::npos&&pl::mainLine(pl::readMain(s,body(s.id,"keys",-1),24))=="Online, 24 ms");
    // The job of the day and who does it best today; none, a job that is not listed and nonsense give nothing.
    {auto of=[](const std::string& today){return pl::readDay("{\"jobs\":[{\"id\":\"000000000007\",\"name\":\"Three zones\"},{\"id\":\"000000000008\",\"name\":\"\u0425\u043e\u043b\u043c\"}]"+today+"}");};
     auto d=of(",\"today\":{\"id\":\"000000000007\",\"left\":9,\"players\":0,\"board\":[]}");CHECK(d.id=="000000000007"&&d.name=="Three zones"&&d.best.empty());
     d=of(",\"today\":{\"id\":\"000000000008\",\"board\":[{\"name\":\"Bea\",\"points\":31},{\"name\":\"Cy\",\"points\":3}]}");CHECK(d.name=="\u0425\u043e\u043b\u043c"&&d.best=="Bea, 31 points");
     CHECK(of(",\"today\":{\"id\":\"000000000007\",\"board\":[{\"name\":\"Bea\",\"ms\":201300}]}").best=="Bea, 3:21.3");
     CHECK(of("").id.empty()&&of(",\"today\":{\"id\":\"000000000009\"}").id.empty()&&of(",\"today\":{\"id\":\"../../policy\"}").id.empty()&&pl::readDay("nonsense").id.empty());}
    CHECK(!pl::readMain(s,body("0123456789abcdef","keys",3),1).why.empty()&&!pl::readMain(s,body(s.id,"none",3),1).why.empty()&&!pl::readMain(s,"nonsense",1).why.empty());
    CHECK(pl::jobLink("openstrand://job/abcdef012345")=="abcdef012345"&&pl::jobLink(" "+pl::jobLinkOf("abcdef012345")+"\r\n")=="abcdef012345"&&pl::jobLink("openstrand://job/abcdef012345/")=="abcdef012345"&&pl::jobLink("https://openstrand-mod.github.io/openstrand/join/#job=abcdef012345/Hold-the-hill")=="abcdef012345"&&pl::jobLink("https://openstrand-mod.github.io/openstrand/join/#job=abcdef012345x/Hold").empty());
    for(auto bad:{"openstrand://job/ABCDEF012345","openstrand://job/abc","openstrand://join/DSG-1","abcdef012345","https://example.org/#job=abcdef012345",""})CHECK(pl::jobLink(bad).empty());
}
int main(int argc,char** argv) {
    mainServerTest();
    if(argc==6&&std::string(argv[1])=="--place") {   // --place DIRECTORY-PORT REGION VERSION EXPECTED
        int r=placeRun(unsigned(std::stoul(argv[2])),argv[3],argv[4],argv[5]);
        if(!r)std::printf("public servers list sockets: quick join in %s -> %s passed\n",argv[3],argv[5]);
        return r;
    }
    if(argc==5&&std::string(argv[1])=="--socket") {
        int r=socketRun(unsigned(std::stoul(argv[2])),unsigned(std::stoul(argv[3])),std::string(argv[4])=="up");
        if(!r)std::puts(std::string(argv[4])=="up"?"public servers list sockets: list, ping, join and the server's own rules passed":"public servers list sockets: a stopped server is listed but not offered passed");
        return r;
    }
    addresses();lists();corpus();fetching();pinging();placing();joining();hostileServers();
    if(failures){std::fprintf(stderr,"%d public servers list checks failed\n",failures);return 1;}
    std::puts("public servers list: address, list validation against the directory's check, ping, order, join and hostile servers passed");
    return 0;
}
