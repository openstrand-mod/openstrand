// The main server without a window or a network (publiclist.h): its rules, the job of the day, job links, the session
// built for a join and what it cannot change. MUTANT_PUBLIST_* must fail here.
#include "publiclist.h"
#include "strand.h"
#include "../mod/config.h"
#include "../common/json.h"
#include <algorithm>
#include <cstdio>
#include "../common/test_support.h"
using namespace launcher;
namespace pl=launcher::publiclist;
template<class F> static bool throws(F f){try{f();}catch(const std::exception&){return true;}return false;}

static void joining() {
    for(bool loopback:{false,true})CHECK(pl::publicAddress("127.0.0.1",loopback)==loopback&&pl::publicAddress("8.8.8.8",loopback));
    for(auto bad:{"","1.2.3","01.2.3.4","10.0.0.1","192.168.1.1","172.16.0.1","169.254.1.1","100.64.0.1","224.0.0.1","256.1.1.1","example.org","::1"})CHECK(!pl::publicAddress(bad));
    pl::Server server;server.id="0123456789abcdef";server.name="Example server";server.address="203.0.114.10";server.port=49100;server.relayPort=49101;server.prefix="public-group";server.players=3;server.capacity=16;
    Session mine;mine.name="Porter One";mine.colour="red";mine.port=49003;mine.playerId=4242;mine.policy="public";mine.buildReceived=false;mine.testMode=true;mine.othersDrawn=7;
    CHECK(throws([&]{pl::join(server,mine);}));                    // not looked at
    server.reached=true;server.pingMs=30;
    auto s=pl::join(server,mine);
    CHECK(s.group==Group::Join&&s.server=="203.0.114.10"&&s.listed.on&&s.listed.port==49100&&s.listed.relayPort==49101&&s.listed.prefix=="public-group");
    CHECK(s.secret==0x01234567u&&worldPort(s)==49100&&relayPort(s)==49101&&worldPrefix(s)=="public-group"&&relayAddress(s)=="203.0.114.10:49101"&&networkPeers(s)=="203.0.114.10");
    // The server sets where to go and nothing else.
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
    // The group invite's own path is unchanged by these fields.
    Session host;host.secret=77;host.port=49002;host.group=Group::Host;CHECK(worldPort(host)==49102&&relayPort(host)==49102&&worldPrefix(host)=="w77"&&worldAddress(host).find("/w77/auth/ds")!=std::string::npos);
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
int main() {
    mainServerTest();joining();
    if(failures){std::fprintf(stderr,"%d main server checks failed\n",failures);return 1;}
    std::puts("main server: its rules, the job of the day, job links and the join passed");
    return 0;
}
