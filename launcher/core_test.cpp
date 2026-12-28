#include "onlinesave.h"
#include "core.h"
#include "group_features.h"
#include "advice.h"
#include "../common/characters.h"
#include "strand.h"
#include "owner.h"
#include "../world/collection.h"
#include "../common/fileio.h"
#include <array>
#include "../world/signatures.h"   // the server's check of a signed call, standing in for the server
#include <chrono>
#include <fstream>
#include <exception>
#include <iostream>
#include <cstdlib>
#include <cctype>
#include <ctime>
#include <map>
#define TEST_LABEL "launcher"
#include "../common/test_support.h"
namespace fs=std::filesystem;
template<class F> static void rejects(F f) {bool rejected=false;try{f();}catch(...){rejected=true;}require_exit_msg(rejected,"invalid input accepted");}
int main(int argc,char** argv) {
    // An exception no check expects (a config the mod refuses) is a failed check, not a crash.
    std::set_terminate([]{try{if(auto e=std::current_exception())std::rethrow_exception(e);}catch(const std::exception& e){std::cerr<<"launcher oracle: "<<e.what()<<'\n';std::_Exit(1);}catch(...){}std::abort();});
    if((argc==5||argc==6)&&std::string(argv[1])=="--group") {   // for test_group.py: what the launcher gives the group's server and the games
        launcher::Session h;h.name="Host";h.port=unsigned(std::stoul(argv[2]));h.secret=uint32_t(std::stoul(argv[3]));h.group=launcher::Group::Host;h.playerId=77;if(argc==6)h.policy=argv[5];
        // As the host's launcher: its key the owner's, and the Steam account that plays (the one in test_group.py's ticket).
        h.ownerKey=std::string(64,'a');h.account=0x12345678;
        for(auto& a:launcher::worldArguments(h,argv[4]))std::cout<<"arg "<<a<<'\n';
        auto hc=mod::parseConfig(launcher::config(h));
        std::cout<<"relay "<<hc.relay<<"\nkey "<<hc.relayKey<<"\nsession "<<hc.session<<"\nhost "<<hc.onlineServer<<'\n';
        ci_invite v{};v.secret=h.secret;v.port=uint16_t(launcher::worldPort(h));v.n=1;v.route[0]={CI_LAN,{127,0,0,1}};
        launcher::Session me;me.name="Joiner";me.playerId=78;
        auto joiner=launcher::groupJoin(v,0,me);
        std::cout<<"join "<<mod::parseConfig(launcher::config(joiner)).onlineServer<<"\njoinaccount "<<launcher::strand::account(joiner,1234)<<'\n';
        auto epic=h;epic.noSteam=true;epic.playerId=79;   // an Epic host: no Steam account to sign in with
        std::cout<<"epichost "<<mod::parseConfig(launcher::config(epic)).onlineServer<<"\nepicaccount "<<launcher::strand::account(epic,0)<<'\n';
        auto epicArgs=launcher::worldArguments(epic,argv[4]);   // the account the Epic host's server is told is his game
        for(size_t i=0;i+1<epicArgs.size();++i)if(epicArgs[i]=="--host-account")std::cout<<"epichostaccount "<<epicArgs[i+1]<<'\n';
        return 0;
    }
    if(argc>=6&&std::string(argv[1]).rfind("--strand",0)==0) {   // for test_group.py: the launcher's side of the server's rules, on a real socket
        namespace st=launcher::strand;st::Target t;t.address=argv[2];t.port=unsigned(std::stoul(argv[3]));t.prefix=argv[4];t.account=argv[5];auto send=st::transport(t,2000);
        if(std::string(argv[1])=="--strand"&&(argc==7||argc==9)) {   // the join: ADDRESS PORT PREFIX ACCOUNT INI [BUILDS OLD]
            std::ifstream f(argv[6],std::ios::binary);std::string ini((std::istreambuf_iterator<char>(f)),{});f.close();
            st::Choices given;if(argc==9){given.offerBuilds=argv[7];given.offerOld=argv[8];}
            auto j=st::join(t,send,ini,given);
            std::ofstream(argv[6],std::ios::binary|std::ios::trunc)<<j.ini;
            std::cout<<"fetched "<<int(j.fetched)<<"\nstart "<<j.start<<"\nmessage "<<j.message<<"\nnotice "<<j.passes.noticeToken<<"\npolicy "<<j.raw<<'\n';
            return 0;
        }
        if(std::string(argv[1])=="--strand-mine"&&argc==6) {   // ADDRESS PORT PREFIX ACCOUNT: the strand view's rows
            std::vector<st::Object> list;std::string why;st::Me me;
            if(!st::fetchMine(t,send,list,why)||!st::fetchMe(t,send,me,why)){std::cout<<"refused "<<why<<'\n';return 0;}
            std::cout<<"me "<<me.text()<<'\n';for(auto& o:list)std::cout<<"row "<<o.id<<' '<<o.state<<' '<<o.likes<<' '<<o.text()<<'\n';
            return 0;
        }
        if(std::string(argv[1])=="--strand-act"&&argc==8) {   // ADDRESS PORT PREFIX ACCOUNT offer|withdraw OBJECT|all
            std::string result,object=argv[7];bool ok=st::act(t,send,argv[6],object=="all"?"":object,result);
            std::cout<<(ok?"done ":"refused ")<<result<<'\n';return 0;
        }
        // Collections (../docs/COLLECTIONS.md), for test_collections.py.
        if(std::string(argv[1])=="--strand-collect"&&argc>=10) {   // ADDRESS PORT PREFIX ACCOUNT RELAY-ID FOLDER NAME|- OBJECT...|near:METRES
            std::vector<std::string> ids;int64_t nearMetres=0;
            for(int i=9;i<argc;++i){std::string a2=argv[i];if(a2.rfind("near:",0)==0)nearMetres=std::stoll(a2.substr(5));else ids.push_back(a2);}
            std::string name=std::string(argv[8])=="-"?std::string():std::string(argv[8]),why;st::Made m;
            if(!st::makeCollection(t,send,ids,nearMetres,name,std::stoull(argv[6]),m,why)){std::cout<<"refused "<<why<<'\n';return 0;}
            auto file=st::saveCollection(argv[7],m.text,name,int64_t(std::time(nullptr)),why);
            std::cout<<"collection "<<m.text<<"\ncount "<<m.count<<"\nfile "<<file<<"\nsaid "<<m.message()<<'\n';return 0;
        }
        if(std::string(argv[1])=="--strand-import"&&argc==9) {   // ADDRESS PORT PREFIX ACCOUNT RELAY-ID here|original FILE (a .dsk file or a pasted text)
            std::string text,description,why;st::Imported m;
            if(!st::loadCollection(argv[8],text,description,why)){std::cout<<"unreadable "<<why<<'\n';return 0;}
            if(!st::importCollection(t,send,text,argv[7],std::stoull(argv[6]),m,why)){std::cout<<"refused "<<why<<'\n';return 0;}
            std::cout<<"imported "<<m.imported<<"\nshared "<<m.shared<<"\nsource "<<m.source<<"\nsaid "<<m.message()<<'\n';return 0;
        }
        return 2;
    }
    // For test_identity.py: the launcher's side of a server that takes keys, as its --dev-direct --dev-start path runs
    // it (--group-host, --group-join with --prepare-only), on a real socket. KEYFILE is a player.key.
    if(argc>=3&&std::string(argv[1]).rfind("--keyed",0)==0) {
        namespace st=launcher::strand;namespace wid=world::identity;
        const std::string mode=argv[1];auto keys=launcher::playerKeys(argv[argc-1]);
        auto print=[](const launcher::Session& s){auto c=mod::parseConfig(launcher::config(s));
            std::cout<<"online "<<c.onlineServer<<"\nrelay "<<c.relay<<"\nkey "<<c.relayKey<<"\nplayer "<<c.playerId<<"\nstrand "<<c.strandNotices<<"\ntoken "<<c.strandToken<<"\noffer "<<c.offerStrand<<"\nbuild "<<c.buildReceived<<'\n';};
        if(mode=="--keyed-keys"&&argc==3){std::cout<<"pub "<<wid::hex(keys.pub)<<"\naccount "<<wid::account(keys.pub)<<"\nrelay "<<wid::relayId(keys.pub)<<"\nshort "<<wid::shortText(keys.pub)<<'\n';return 0;}
        if((mode=="--keyed-host"||mode=="--keyed-host-config")&&argc==6) {   // PORT SECRET WORLD-FILE KEYFILE: the server's command line, or the host's game
            launcher::Session h;h.name="Host";h.port=unsigned(std::stoul(argv[2]));h.secret=uint32_t(std::stoul(argv[3]));h.group=launcher::Group::Host;h.playerId=77;h.policy="public";
            h.ownerKey=wid::hex(keys.pub);
            if(mode=="--keyed-host"){for(auto& a:launcher::worldArguments(h,argv[4]))std::cout<<"arg "<<a<<'\n';return 0;}
            auto t=st::target(h,0);t.keys=&keys;st::Passes p;bool keyed=false;std::string why;   // launch_win.h: after the server starts, before the config
            if(!st::hostPasses(t,st::transport(t,2000),20,p,keyed,why)){std::cout<<"refused "<<why<<'\n';return 0;}
            if(keyed)st::usePasses(h,p);
            st::useNoticeToken(h,p);
            std::cout<<"keyed "<<keyed<<"\naccount "<<t.account<<'\n';print(h);return 0;}
        if(mode=="--keyed-join"&&(argc==7||argc==9)) {   // ADDRESS PORT SECRET INI [BUILDS OLD] KEYFILE: the join, then the game's config
            ci_invite v{};v.secret=uint32_t(std::stoul(argv[4]));v.port=uint16_t(std::stoul(argv[3]));v.n=1;v.route[0].kind=CI_LAN;
            auto ip=mod::peerAddress(argv[2]);require_exit_msg(ip.has_value(),"address");for(int i=0;i<4;++i)v.route[0].ip[i]=uint8_t(*ip>>(24-8*i));
            std::ifstream f(argv[5],std::ios::binary);std::string ini((std::istreambuf_iterator<char>(f)),{});f.close();
            // The player's name as the launcher keeps it (launcher.ini name=), as the real launcher's Session has it.
            launcher::Session me;me.name="Joiner";me.playerId=78;
            if(auto at=ini.find("\nname=");at!=std::string::npos){auto e=ini.find_first_of("\r\n",at+6);me.name=ini.substr(at+6,e==std::string::npos?std::string::npos:e-at-6);}
            auto s=launcher::groupJoin(v,0,me);
            auto t=st::target(s,0);t.keys=&keys;
            st::Choices given;if(argc==9){given.offerBuilds=argv[6];given.offerOld=argv[7];}
            auto j=st::join(t,st::transport(t,2000),ini,given);std::ofstream(argv[5],std::ios::binary|std::ios::trunc)<<j.ini;
            std::cout<<"fetched "<<int(j.fetched)<<"\nstart "<<j.start<<"\nkeyed "<<j.keyed<<"\naccount "<<j.target.account<<"\nmessage "<<j.message<<'\n';
            if(j.start){st::usePolicy(s,j.policy);if(j.keyed)st::usePasses(s,j.passes);st::useNoticeToken(s,j.passes);print(s);auto c=mod::parseConfig(launcher::config(s));
                std::cout<<"play "<<c.shareStoryCases<<' '<<c.storyFinish<<' '<<c.storyEarlyFinish<<' '<<c.cutsceneSkip<<' '<<c.groupBosses<<' '<<c.quickChat<<'\n';}
            return 0;}
        if(mode=="--keyed-friends"&&argc==7) {   // PORT SECRET ADD|- SHOW|- KEYFILE: the friends window's change as this key, then the list
            launcher::Session me;me.name="Joiner";me.playerId=78;me.group=launcher::Group::Join;me.port=unsigned(std::stoul(argv[2]))-100;me.secret=uint32_t(std::stoul(argv[3]));
            auto t=st::target(me,0);t.keys=&keys;st::Policy p;std::string why;
            if(st::fetchPolicy(t,st::transport(t,2000),p)!=st::Fetch::Ok||!st::identify(t,p,int64_t(std::time(nullptr)),why)){std::cout<<"refused "<<why<<'\n';return 0;}
            st::Friends f;std::string add=argv[4],show=argv[5];
            bool ok=add=="-"&&show=="-"?st::fetchFriends(t,st::transport(t,2000),f,why):st::changeFriends(t,st::transport(t,2000),add=="-"?std::vector<std::string>{}:std::vector<std::string>{add},{},show=="-"?"":show,f,why);
            if(!ok){std::cout<<"refused "<<why<<'\n';return 0;}
            std::cout<<"show "<<f.show<<'\n';for(auto& x:f.list)std::cout<<"friend "<<x.key<<'\n';return 0;}
        if(mode=="--keyed-signed"&&argc==8) {   // PORT PREFIX METHOD CALL BODY KEYFILE: one signed call's headers, for the test to send
            st::Target t;t.address="127.0.0.1";t.port=unsigned(std::stoul(argv[2]));t.prefix=argv[3];t.keys=&keys;st::Policy p;
            require_exit_msg(st::fetchPolicy(t,st::transport(t,2000),p)==st::Fetch::Ok,"the policy of the keyed server");
            const std::string target="/"+t.prefix+"/coop/"+argv[5];
            std::cout<<"target "<<target<<'\n';
            for(auto& h:wid::signRequest(keys,argv[4],target,p.server,argv[6],p.time?p.time:int64_t(std::time(nullptr)),wid::newNonce()))std::cout<<"header "<<h.first<<' '<<h.second<<'\n';
            return 0;}
        return 2;
    }
    // For test_owner.py: the owner's calls as the launcher's --dev-direct --owner-... path makes them (owner::run), on a
    // real socket, from the host's launcher: PORT SECRET KIND [TARGET [VALUE] | PRESET|- SET...] KEYFILE; the report.
    if(argc>=6&&std::string(argv[1])=="--owner-run") {
        namespace ow=launcher::owner;auto keys=launcher::playerKeys(argv[argc-1]);
        launcher::Session h;h.name="Host";h.port=unsigned(std::stoul(argv[2]));h.secret=uint32_t(std::stoul(argv[3]));h.group=launcher::Group::Host;h.playerId=77;h.policy="public";
        h.ownerKey=world::identity::hex(keys.pub);
        ow::Action a;a.kind=argv[4];std::vector<std::string> rest(argv+5,argv+argc-1);
        if(a.kind=="policy"){if(!rest.empty()&&rest[0]!="-")a.preset=rest[0];if(!rest.empty())a.sets.assign(rest.begin()+1,rest.end());}
        else{if(rest.size()>0)a.target=rest[0];if(rest.size()>1)a.value=rest[1];}
        auto t=launcher::strand::target(h,0);t.keys=&keys;
        std::cout<<ow::run(t,launcher::strand::transport(t,2000),a).dump()<<'\n';return 0;
    }
    {launcher::Session s;s.colour="purple";s.name="Ann";s.playerId=77;auto t=launcher::strand::target(s,123);t.account="ann";
     require_exit_msg(t.colour=="purple"&&t.relayId==77,"chosen colour follows the player's session");
     std::string token,why;bool sent=false;
     launcher::strand::Transport transport=[&](const std::string&,const std::string&,const auto&,const std::string& body,launcher::strand::Http& out){auto d=json::parse(body);sent=d.get("colour").string()=="purple"&&d.get("relay_id").string()=="77"&&d.get("name").string()=="Ann";out.status=200;out.body="{\"token\":\"pass123\"}";return true;};
     require_exit_msg(launcher::strand::takeNoticeToken(t,transport,token,why)&&sent,"Your colour sent during sign-in preparation");
     unsigned calls=0;launcher::strand::Transport old=[&](const std::string&,const std::string&,const auto&,const std::string& body,launcher::strand::Http& out){++calls;bool named=json::parse(body).has("name");out.status=named?400:200;out.body=named?"{}":"{\"format\":1,\"token\":\"Ab12cd34Ab12cd34\"}";return true;};
     require_exit_msg(launcher::strand::takeNoticeToken(t,old,token,why)&&calls==2&&!token.empty(),"a server that does not know the name still gives a token");}
    require_exit_msg(argc==2,"temporary test root required");fs::path root=argv[1];fs::create_directories(root);
    launcher::Session s;s.name="Porter";s.port=49003;s.secret=0x12345678;
    // The retired two-player link's keys: no launcher config is written with one (the mod only reads them to ignore them).
    const std::vector<std::string> retired{"peer","peer_slot","udp_port","peer_udp_port","role","bind","partner","partner_gear","partner_marker","partner_vehicle","partner_cart","partner_likes","partner_shout","partner_shout_voice","partner_scan","partner_vitals","carry_visual","notices","share_environment","share_enemies","share_orders","share_order_units","share_roads","share_saved_structures","link","impairment","fault"};
    auto noRetired=[&](const std::string& text,const char* what){for(auto& k:retired)require_exit_msg(text.find("\""+k+"\"")==std::string::npos,std::string(what)+" writes the retired key "+k);};
    {   // Play solo: the game-thread hook and nothing networked: no peer, no server, no relay, no online server.
        launcher::writeConfig(root,s);
        std::ifstream f(root/"redirect-data/mod/mod.json");std::string bytes((std::istreambuf_iterator<char>(f)),{});auto c=mod::parseConfig(bytes);
        require_exit_msg(c.slot==0&&c.session==s.secret&&c.nickname=="Porter"&&c.required&&!c.selfTick&&c.gameThread&&c.puppetProbe&&c.helpPage&&!c.autoContinue&&!c.virtualPad,"session and solo defaults");
        require_exit_msg(c.server.empty()&&c.relay.empty()&&c.onlineServer.empty()&&c.playerId==0&&c.others==0&&!c.partnerTag&&!c.serverInfo&&!c.testMode.on,"a solo game has no server and meets nobody");
        require_exit_msg(c.jobs&&c.strandbox&&c.strandboxKey==0x75&&c.jobActions=="boss"&&c.jobToken.empty(),"he can build alone and try all of it");
        {auto none=s;none.choices.strandboxKey=0;const auto quiet=mod::parseConfig(launcher::config(none));require_exit_msg(quiet.strandbox&&quiet.strandboxKey==0,"with the key he chose, or none");}
        require_exit_msg(bytes.find("\"server\"")==std::string::npos&&bytes.find("\"relay\"")==std::string::npos&&bytes.find("\"online_server\"")==std::string::npos&&bytes.find("\"discovery_sha256\"")!=std::string::npos,"the solo config text");
        noRetired(bytes,"a solo config");
        require_exit_msg(launcher::worldArguments(s,"D").empty()&&launcher::networkPeers(s)=="127.0.0.1","a solo game runs no server and the proxy lists loopback only");
        auto other=s;other.port=49000;require_exit_msg(launcher::config(other)==bytes,"a solo config does not depend on the host port");
        other.port=1;require_exit_msg(launcher::config(other)==bytes,"or on a port that no group could use");}
    {   // Test mode in the player's own solo game: his choice, off by default.
        require_exit_msg(!mod::parseConfig(launcher::config(s)).testMode.on,"no test mode by default");
        auto t=s;t.testMode=true;auto c=mod::parseConfig(launcher::config(t)).testMode;require_exit_msg(c.on&&c.materialsKey==0x55,"Settings: test mode in a solo game");
        auto server=s;server.serverTestMode=true;require_exit_msg(!mod::parseConfig(launcher::config(server)).testMode.on,"a server's rules do not reach a solo game");}
    {   // Group play: no partner. One player hosts the server (shared world and relay, one key); every
        // player's game names that server and nothing else; a group invite carries the key, the port and the routes.
        using launcher::Group;
        launcher::Session h;h.name="Porter";h.port=49003;h.secret=0x12345678;h.group=Group::Host;h.playerId=123456789012345ull;
        auto hc=mod::parseConfig(launcher::config(h));
        require_exit_msg(hc.server=="127.0.0.1"&&hc.slot==3,"a group player's server and slot");
        {auto few=h;few.othersDrawn=4;auto many=h;many.othersDrawn=40;require_exit_msg(mod::parseConfig(launcher::config(few)).others==4&&mod::parseConfig(launcher::config(many)).others==32,"the player's choice of bodies, at most 32");}
        require_exit_msg(hc.others==launcher::GroupOthers&&hc.relay=="127.0.0.1:49103"&&hc.relayKey=="w305419896"&&hc.playerId==h.playerId&&hc.partnerTag&&hc.session==h.secret&&hc.gameThread&&hc.puppetProbe&&hc.required,"group host config");
        require_exit_msg(hc.othersGear&&hc.othersCarry==launcher::GroupCarried,"a group game shows what other players wear and carry");
        require_exit_msg(hc.helpPage&&hc.serverInfo,"a group game has the hold-F1 page and the server page");
        // Other players' structures built when they arrive: the player's setting, on unless he turned it off.
        require_exit_msg(hc.buildReceived,"a group game builds other players' structures when they arrive");
        require_exit_msg(hc.buildSocial,"and shows their builders' names and likes");
        {auto off=h;off.buildReceived=false;auto oc=mod::parseConfig(launcher::config(off));require_exit_msg(!oc.buildReceived&&!oc.buildSocial,"unless the player turned it off");}
        // Test mode in group play: the server's rules, never the player's own Settings choice.
        require_exit_msg(!hc.testMode.on,"no test mode unless the server's rules say so");
        require_exit_msg(!hc.freeBuild,"no free build unless the server's rules say so");
        {auto rules=h;rules.serverFreeBuild=true;require_exit_msg(mod::parseConfig(launcher::config(rules)).freeBuild,"the server's rule reaches its games");}
        {auto rules=h;require_exit_msg(!mod::parseConfig(launcher::config(rules)).powers,"powers only where the server has them");rules.serverPowers=true;require_exit_msg(mod::parseConfig(launcher::config(rules)).powers,"powers for everyone");}
        {auto own=h;own.testMode=true;require_exit_msg(!mod::parseConfig(launcher::config(own)).testMode.on,"the player's own choice does not put a group game in test mode");
         auto rules=h;rules.serverTestMode=true;auto t=mod::parseConfig(launcher::config(rules)).testMode;
         require_exit_msg(t.on&&t.materialsKey==0x55&&t.stamina&&t.blood,"the server's rules put every game there in test mode (U, stamina, blood)");}
        require_exit_msg(hc.onlineServer=="http://127.0.0.1:49103/w305419896/auth/ds","the host's game signs in on loopback, as its own account");
        {auto epic=h;epic.noSteam=true;epic.playerId=91;
         require_exit_msg(mod::parseConfig(launcher::config(epic)).onlineServer=="http://127.0.0.1:49103/w305419896/k/p91/auth/ds","an Epic host has no Steam account: his game signs in under its own name");
         epic.signInTicket="9f8e7d6c5b4a39281706f5e4d3c2b1a0";
         require_exit_msg(mod::parseConfig(launcher::config(epic)).onlineServer=="http://127.0.0.1:49103/w305419896/t/9f8e7d6c5b4a39281706f5e4d3c2b1a0/auth/ds","on a server that takes keys the ticket names him");}
        noRetired(launcher::config(h),"a group host's config");
        auto a=launcher::worldArguments(h,"D");
        require_exit_msg(a==std::vector<std::string>{"--port","49103","--bind","0.0.0.0","--prefix","w305419896","--data","D","--idle-exit","21600","--policy","friends","--relay-port","49103","--relay-key","w305419896","--default-name",h.name},"group server command line: shared world, rules and relay");
        {auto pub=h;pub.policy="public";auto b=launcher::worldArguments(pub,"D");require_exit_msg(b[10]=="--policy"&&b[11]=="public","the host's choice of rules for a new world");
         auto other=h;other.policy="club";rejects([&]{launcher::worldArguments(other,"D");});}
        require_exit_msg(launcher::worldName("Anna")=="Anna"&&launcher::worldName("A very long name indeed")=="A very long"&&launcher::worldName("  Bo ")=="Bo"&&launcher::worldName("").empty()&&launcher::worldName("a\nb").empty()&&launcher::worldName("\xff").empty()&&launcher::worldName("\xc0\x80").empty()&&launcher::worldName("\xed\xa0\x80").empty()&&launcher::worldName("Ann\xed\xa0\x80").empty()
              &&launcher::worldName("\xc3\x84\xc3\x84\xc3\x84\xc3\x84\xc3\x84\xc3\x84\xc3\x84\xc3\x84\xc3\x84").size()==16,"a player's name as a server's name");
        require_exit_msg(a[a.size()-3]==hc.relayKey&&hc.onlineServer.find("/"+a[5]+"/")!=std::string::npos,"one key for the server and the games");
        require_exit_msg(launcher::networkPeers(h)=="127.0.0.1"&&launcher::networkPeers(s)=="127.0.0.1","the proxy lists the server in group play, loopback alone otherwise");
        std::vector<ci_route> routes{{CI_LAN,{192,168,1,20}},{CI_VPN,{100,70,1,2}}};
        auto code=launcher::groupInvite(h.secret,launcher::worldPort(h),routes);
        require_exit_msg(code.rfind("DSG-",0)==0,"group invite prefix");
        cr_result r{};bool group=false;
        for(auto text:{code,"openstrand://join/"+code,"https://openstrand-mod.github.io/openstrand/join/#"+code,"  "+code+"\n",
                       "deathstranding-coop://join/"+code,"https://tommodotcommo.github.io/death-stranding-coop/join/#"+code}) {   // links made under the earlier name still join
            int kind=launcher::recognise(text,r,group);
            require_exit_msg((kind==CR_INVITE||kind==CR_LINK)&&group&&r.invite.secret==h.secret&&r.invite.port==49103&&r.invite.n==2&&r.invite.route[1].ip[0]==100,"group invite round trip");}
        ci_invite lobby{};lobby.secret=7;lobby.port=49000;lobby.n=1;lobby.route[0]={CI_LAN,{192,168,1,20}};char text[CI_CODE_MAX];
        require_exit_msg(ci_encode(&lobby,"DS",text,sizeof(text))>0,"an earlier DS invite");
        {cr_result q{};bool g=true;require_exit_msg(launcher::recognise(text,q,g)==CR_INVITE&&!g&&q.invite.secret==7&&q.invite.port==49000,"an earlier two-player DS invite is read as one (and refused by the window: it is not a group's)");}
        {ci_invite old{};const char* other=nullptr;require_exit_msg(ci_decode(code.data(),code.size(),"DS",&old,&other)==CI_WRONG_GAME,"a group invite is never taken for a DS invite");}
        require_exit_msg(ci_encode(&lobby,"MDK2",text,sizeof(text))>0,"another game's invite");
        {cr_result q{};bool g=true;require_exit_msg(launcher::recognise(text,q,g)==CR_ERROR&&!g&&q.error==CI_WRONG_GAME,"another game's invite is refused as before");}
        {auto damaged=code;damaged[8]=damaged[8]=='1'?'2':'1';cr_result q{};bool g=false;require_exit_msg(launcher::recognise(damaged,q,g)==CR_ERROR&&g&&q.error!=CI_WRONG_GAME,"a damaged group invite is refused as a group invite");}
        for(auto more:{code+" 203.0.113.5",code+"\n(203.0.113.5)","203.0.113.5 "+code,"Here it is: "+code+". See you!"}){cr_result q{};bool g=false;
            require_exit_msg(launcher::recognise(more,q,g)==CR_INVITE&&g&&q.invite.secret==r.invite.secret&&q.invite.port==r.invite.port,"an invite with an address or words around it");}
        {cr_result q{};bool g=true;require_exit_msg(launcher::recognise("192.168.1.20:49000",q,g)==CR_ADDRESS&&!g,"addresses as before");}
        require_exit_msg(launcher::groupInvite(0,49103,routes).empty()&&launcher::groupInvite(1,1023,routes).empty()&&launcher::groupInvite(1,65536,routes).empty()&&launcher::groupInvite(1,49103,{}).empty(),"no invite without a key, a server port or a route");
        require_exit_msg(launcher::groupRoute(r.invite,{false,true})==1&&launcher::groupRoute(r.invite,{true,true})==0&&launcher::groupRoute(r.invite,{false,false})==-1&&launcher::groupRoute(r.invite,{})==-1,"the first route whose server answered");
        launcher::Session me;me.name="Fragile";me.playerId=77;
        auto j=launcher::groupJoin(r.invite,1,me);auto jc=mod::parseConfig(launcher::config(j));
        require_exit_msg(jc.server=="100.70.1.2"&&jc.relay=="100.70.1.2:49103"&&jc.relayKey==hc.relayKey&&jc.session==hc.session&&jc.playerId==77&&jc.slot==3&&jc.nickname=="Fragile"&&jc.others==launcher::GroupOthers,"a joiner's config names the server from the invite");
        require_exit_msg(jc.onlineServer=="http://100.70.1.2:49103/w305419896/auth/ds","a joiner on another PC signs in as its own account");
        {auto epic=me;epic.noSteam=true;
         require_exit_msg(mod::parseConfig(launcher::config(launcher::groupJoin(r.invite,1,epic))).onlineServer=="http://100.70.1.2:49103/w305419896/k/p77/auth/ds","an Epic joiner on another PC signs in under its own name (no Steam account)");}
        require_exit_msg(jc.buildReceived,"a joiner builds other players' structures too");
        {   // Through Steam: the invite names the host's Steam account, the server is behind a door on this PC, and the joiner is still somebody else than the host.
            auto sc=launcher::groupInvite(h.secret,launcher::worldPort(h),routes,76561198000000001ull);cr_result q{};bool g=false;
            require_exit_msg(launcher::recognise(sc,q,g)==CR_INVITE&&g&&(q.invite.flags&CI_FLAG_STEAM)&&q.invite.steam_lobby==76561198000000001ull&&q.invite.n==int(routes.size()),"the invite with the host's Steam account");
            require_exit_msg(!launcher::groupInvite(h.secret,launcher::worldPort(h),{},76561198000000001ull).empty()&&!(r.invite.flags&CI_FLAG_STEAM),"through Steam alone; without it nothing of Steam is in the invite");
            auto mineToo=me;mineToo.account=77;auto js=launcher::groupJoinSteam(q.invite,49140,mineToo);auto jc=mod::parseConfig(launcher::config(js));
            require_exit_msg(js.steam&&jc.onlineServer=="http://127.0.0.1:49140/w305419896/auth/ds"&&jc.relay=="127.0.0.1:49140"&&launcher::keylessAccount(js)==std::to_string(76561197960265728ull+77),"a joiner through Steam signs in as their own Steam account");
        }
        {auto off=me;off.buildReceived=false;require_exit_msg(!mod::parseConfig(launcher::config(launcher::groupJoin(r.invite,1,off))).buildReceived,"a joiner's own setting");}
        require_exit_msg(launcher::networkPeers(j)=="100.70.1.2","a joiner's proxy lists the server and nothing else");
        require_exit_msg(launcher::worldArguments(j,"D").empty(),"only the host runs the group's server");
        auto third=me;third.name="Deadman";third.playerId=78;auto t=mod::parseConfig(launcher::config(launcher::groupJoin(r.invite,0,third)));
        require_exit_msg(t.server=="192.168.1.20"&&t.session==jc.session&&t.relayKey==jc.relayKey&&t.playerId!=jc.playerId,"more than two players join one server");
        rejects([&]{launcher::groupJoin(r.invite,-1,me);});rejects([&]{launcher::groupJoin(r.invite,2,me);});
        {auto wrong=r.invite;wrong.port=1023;rejects([&]{launcher::groupJoin(wrong,0,me);});}
        // Any server port 1024..65535 joins, and is the world's port as given (not the old 49100..49114).
        for(unsigned port:{1024u,1100u,49115u,50100u,65535u}){auto any=r.invite;any.port=uint16_t(port);auto joined=launcher::groupJoin(any,0,me);
            require_exit_msg(launcher::worldPort(joined)==port&&launcher::relayPort(joined)==port&&!mod::parseConfig(launcher::config(joined)).server.empty(),"a group invite for any server port joins at that port");}
        require_exit_msg(launcher::groupInvite(r.invite.secret,1024,routes)!=""&&launcher::groupInvite(r.invite.secret,65535,routes)!="","invites for the lowest and the highest port");
        {auto nobody=me;nobody.playerId=0;rejects([&]{launcher::groupJoin(r.invite,0,nobody);});}
        {auto local=r.invite;local.route[0]={CI_LAN,{127,0,0,1}};
         require_exit_msg(mod::parseConfig(launcher::config(launcher::groupJoin(local,0,me))).onlineServer=="http://127.0.0.1:49103/w305419896/k/p77/auth/ds","a joiner on the host's PC (one Steam account) signs in under its own name");}
        for(uint64_t random:{uint64_t(0),uint64_t(1),~uint64_t(0),uint64_t(0x123456789abcdefull),(uint64_t(1)<<49)-1,uint64_t(1)<<49})require_exit_msg(launcher::playerIdValid(launcher::playerId(random)),"a player number the mod's config takes, never 0");
        require_exit_msg(launcher::playerId(5)!=launcher::playerId(6)&&!launcher::playerIdValid(0)&&launcher::playerIdValid(launcher::PlayerIdMax)&&!launcher::playerIdValid(launcher::PlayerIdMax+1),"player number range");
        require_exit_msg(launcher::redact("\"strand_notices\":true,\"strand_token\":\"Ab12cd34\"}")=="\"strand_notices\":true,\"strand_token\":\"<hidden>\"}","a game's notice token is hidden in diagnostics");
        require_exit_msg(launcher::redact("\"relay_key\":\"w305419896\",\"online_server\":\"http://127.0.0.1:49103/w305419896/k/p77/auth/ds\" "+code+" x")
              =="\"relay_key\":\"<hidden>\",\"online_server\":\"http://127.0.0.1:49103/w<hidden>/k/p77/auth/ds\" DSG-<hidden> x","the group's key is hidden in diagnostics in every form");
        require_exit_msg(launcher::redact("data/world/world.json /w12x /w1234567890123/ DSG-AB")=="data/world/world.json /w12x /w1234567890123/ DSG-AB","only the key's own forms change");
        require_exit_msg(launcher::redact("\"online_server\":\"http://127.0.0.1:49103/w305419896/t/9f8e7d6c5b4a39281706f5e4d3c2b1a0/auth/ds\" /t/ab /t/x")
              =="\"online_server\":\"http://127.0.0.1:49103/w<hidden>/t/<hidden>/auth/ds\" /t/ab /t/x","a sign-in ticket is hidden in diagnostics");
        // Identity keys: the game signs in with the ticket and says HELLO with the relay token the launcher took, as the
        // relay id made from its key; the host gives his server his key as the owner's.
        {auto k=h;k.signInTicket="9f8e7d6c5b4a39281706f5e4d3c2b1a0";k.relayToken="0a1b2c3d4e5f60718293a4b5c6d7e8f9";k.playerId=123456;k.ownerKey=std::string(64,'c');
         auto kc=mod::parseConfig(launcher::config(k));
         require_exit_msg(kc.onlineServer=="http://127.0.0.1:49103/w305419896/t/9f8e7d6c5b4a39281706f5e4d3c2b1a0/auth/ds"&&kc.relayKey==k.relayToken&&kc.playerId==123456,"a keyed host signs in with their ticket and says HELLO with their token");
         auto ka=launcher::worldArguments(k,"D");require_exit_msg(ka.size()==a.size()+2&&ka[ka.size()-2]=="--owner"&&ka.back()==k.ownerKey,"the host's key is the owner's");
         auto kj=launcher::groupJoin(r.invite,0,me);kj.signInTicket="abc123";kj.relayToken="tok9";auto kjc=mod::parseConfig(launcher::config(kj));
         require_exit_msg(kjc.onlineServer=="http://192.168.1.20:49103/w305419896/t/abc123/auth/ds"&&kjc.relayKey=="tok9","a keyed joiner too");
         auto same=r.invite;same.route[0]={CI_LAN,{127,0,0,1}};auto kl=launcher::groupJoin(same,0,me);kl.signInTicket="abc123";
         require_exit_msg(mod::parseConfig(launcher::config(kl)).onlineServer=="http://127.0.0.1:49103/w305419896/t/abc123/auth/ds","on the host's PC the ticket names the host, not a name in the address");}
        // A server without keys (the Friends preset) knows the host's game by the account it signs in as, never by the owner
        // key: the host's launcher names that account to its server (--host-account), so his game leads the group there.
        {auto steam=h;steam.account=0x12345678;steam.ownerKey=std::string(64,'c');auto sa=launcher::worldArguments(steam,"D");
         require_exit_msg(sa.size()==a.size()+4&&sa[sa.size()-4]=="--owner"&&sa[sa.size()-2]=="--host-account"&&sa.back()=="76561198265685624"
                          &&sa.back()==launcher::strand::account(steam,steam.account),"a Steam host names his game to his server by his Steam id");
         auto epic=steam;epic.noSteam=true;epic.account=0;epic.playerId=91;auto ea=launcher::worldArguments(epic,"D");
         require_exit_msg(ea.back()=="p91"&&ea[ea.size()-2]=="--host-account"&&ea.back()==launcher::strand::account(epic,0),"an Epic host names his game by the name in its address");
         auto unknown=h;unknown.account=0;require_exit_msg(launcher::worldArguments(unknown,"D")==a&&launcher::keylessAccount(unknown).empty(),"no Steam account known: no host account");
         auto local=r.invite;local.route[0]={CI_LAN,{127,0,0,1}};auto lj=launcher::groupJoin(local,0,me);lj.account=0x12345678;
         require_exit_msg(launcher::keylessAccount(lj)=="p77"&&launcher::keylessAccount(launcher::groupJoin(r.invite,1,me)).empty(),"a joiner on the host's PC is his name; one on another PC with no Steam account known is nobody");
         launcher::Session alone;alone.account=0x12345678;require_exit_msg(launcher::keylessAccount(alone).empty(),"a solo game has no server account");}
    }
    {   // This install's key: made once, kept, the same on every start; a damaged file is an error and stays as it was.
        namespace wid=world::identity;auto file=root/"player.key";std::error_code ec;fs::remove(file,ec);
        auto first=launcher::playerKeys(file),again=launcher::playerKeys(file);
        std::ifstream f(file,std::ios::binary);std::string text((std::istreambuf_iterator<char>(f)),{});f.close();
        require_exit_msg(first.pub==again.pub&&first.seed==again.seed&&text.find("ed25519-seed "+wid::hex(first.seed))!=std::string::npos,"the key is made once and kept");
        require_exit_msg(wid::keysFromSeed(first.seed).pub==first.pub&&wid::shortText(first.pub).size()==19,"the public half comes from the kept seed");
        std::ofstream(file,std::ios::binary|std::ios::trunc)<<"ed25519-seed zz\n";rejects([&]{launcher::playerKeys(file);});
        std::ifstream g(file,std::ios::binary);std::string after((std::istreambuf_iterator<char>(g)),{});require_exit_msg(after=="ed25519-seed zz\n","a damaged key file is never replaced");
        fs::remove(file,ec);
    }
    {   // A group server's rules (strand.h): read before the game connects and shown with the player's own choices for
        // that server, which are kept per server in launcher.ini and sent; then what he has there.
        namespace st=launcher::strand;using launcher::Group;
        launcher::Session h;h.name="Porter";h.port=49003;h.secret=0x12345678;h.group=Group::Host;h.playerId=77;
        require_exit_msg(st::account(h,1234)=="76561197960266962"&&st::account(h,0).empty(),"the host's game signs in as their Steam account");
        auto t=st::target(h,1234);require_exit_msg(t.address=="127.0.0.1"&&t.port==49103&&t.prefix=="w305419896","the host's launcher asks its own server");
        ci_invite v{};v.secret=h.secret;v.port=49103;v.n=1;v.route[0]={CI_LAN,{127,0,0,1}};launcher::Session me;me.name="Joiner";me.playerId=78;
        auto local=launcher::groupJoin(v,0,me);require_exit_msg(st::account(local,1234)=="p78","a joiner on the host's PC acts as the name their game signs in with, never as the host's Steam account");
        v.route[0]={CI_LAN,{192,168,1,20}};auto far=launcher::groupJoin(v,0,me);
        require_exit_msg(st::account(far,99)=="76561197960265827"&&st::target(far,99).address=="192.168.1.20","a joiner on another PC is their own Steam account at the server's address");
        {   // a player with no account to name on a no-key server is told in the store's words
            st::Target steamPlayer,epicPlayer;epicPlayer.noSteam="Epic Games";
            auto sw=st::noAccount(steamPlayer),ew=st::noAccount(epicPlayer),lw=st::noAccount(epicPlayer,false);
            require_exit_msg(sw.find("Start Steam")!=std::string::npos,"a Steam player is told to start Steam");
            require_exit_msg(ew.find("Start Steam")==std::string::npos&&ew.find("keys")!=std::string::npos&&ew.find("Epic")!=std::string::npos,"an Epic player is not told to sign in to Steam, and is told what works");
            epicPlayer.noSteam="Xbox app";require_exit_msg(st::noAccount(epicPlayer).find("Xbox app copy has none")!=std::string::npos,"an Xbox player reads their own store's name");
            require_exit_msg(lw[0]=='t'&&lw.substr(1)==ew.substr(1),"the same sentence continues a longer one");
        }
        const std::string doc=R"({"format":1,"server":"a1b2c3d4e5f6a7b8","preset":"public","players":{"count":2,"limit":16},"settings":[)"
            R"({"key":"join","value":"open","preset":"open","text":"Open to anyone."},{"key":"build","value":"everyone","preset":"members","text":"What any player builds here may be shared."},)"
            R"({"key":"offer_builds","value":"ask","preset":"yes","text":"Unless you choose otherwise, what you build here waits for your answer."},)"
            R"({"key":"offer_old","value":"no","preset":"no","text":"Your older strand is not taken over."}]})";
        auto p=st::parsePolicy(doc);
        require_exit_msg(p.server=="a1b2c3d4e5f6a7b8"&&p.preset=="public"&&p.players==2&&p.limit==16&&p.settings.size()==4&&p.value("build")=="everyone","the policy read");
        auto shown=p.text();require_exit_msg(shown.find("What any player builds here may be shared. (the owner changed this from the preset's members)")!=std::string::npos&&shown.find("2 of 16 players")!=std::string::npos
                                  &&shown.find("act for any player")!=std::string::npos,"the policy in words, with what the owner changed and that there is no identity");
        auto d=st::defaults(p);require_exit_msg(d.offerBuilds=="ask"&&d.offerOld=="no","a player who chose nothing has the server's choices");
        {   // A policy may hold up to 1024 settings (the server lists 64 now), never more.
            auto many=[&](size_t extra){std::string d=doc.substr(0,doc.size()-2);for(size_t i=0;i<extra;++i)d+=R"(,{"key":"rule)"+std::to_string(i)+R"(","value":"on","preset":"on","text":"A rule."})";return d+"]}";};
            require_exit_msg(st::parsePolicy(many(29)).settings.size()==33&&st::parsePolicy(many(60)).settings.size()==64&&st::parsePolicy(many(1020)).settings.size()==1024,"33, 64 and up to 1024 settings read");
            bool refused=false;try{st::parsePolicy(many(1021));}catch(const std::exception&){refused=true;}require_exit_msg(refused,"1025 settings refused");}
        {   // Test mode: the server's rules decide for its games; a server without the setting (older) is off.
            launcher::Session g;st::usePolicy(g,p);require_exit_msg(!g.serverTestMode,"no test_mode setting: off");
            auto on=st::parsePolicy(doc.substr(0,doc.size()-2)+R"(,{"key":"test_mode","value":"on","preset":"off","text":"Test mode: unlimited materials (U), stamina and blood for everyone here."}]})");
            st::usePolicy(g,on);require_exit_msg(g.serverTestMode&&on.text().find("Test mode: unlimited materials (U)")!=std::string::npos,"test_mode on: the game starts in test mode, and the rules shown say so");
            auto off=st::parsePolicy(doc.substr(0,doc.size()-2)+R"(,{"key":"test_mode","value":"off","preset":"off","text":"No test mode: the game plays as usual."}]})");
            st::usePolicy(g,off);require_exit_msg(!g.serverTestMode,"test_mode off: not in test mode");
            // The world: the server's id goes to the game only where the rule says server.
            require_exit_msg(g.serverWorld.empty(),"no world setting: the save's structures stay");
            auto own=st::parsePolicy(doc.substr(0,doc.size()-2)+R"(,{"key":"world","value":"server","preset":"server","text":"Only what is on this server stands."}]})");
            st::usePolicy(g,own);require_exit_msg(g.serverWorld=="a1b2c3d4e5f6a7b8","world server: the game is told which server's structures stand");
            auto saves=st::parsePolicy(doc.substr(0,doc.size()-2)+R"(,{"key":"world","value":"save","preset":"server","text":"The save's stay."}]})");
            st::usePolicy(g,saves);require_exit_msg(g.serverWorld.empty(),"world save: it is not");
            require_exit_msg(!g.serverFreeBuild,"no free_build setting: off");
            auto free=st::parsePolicy(doc.substr(0,doc.size()-2)+R"(,{"key":"free_build","value":"on","preset":"off","text":"Free build."}]})");
            st::usePolicy(g,free);require_exit_msg(g.serverFreeBuild,"free_build on: the game starts with it");
            auto usual=st::parsePolicy(doc.substr(0,doc.size()-2)+R"(,{"key":"free_build","value":"off","preset":"off","text":"Usual."}]})");
            st::usePolicy(g,usual);require_exit_msg(!g.serverFreeBuild&&!g.serverPowers,"free_build off: not");
            auto powers=st::parsePolicy(doc.substr(0,doc.size()-2)+R"(,{"key":"powers","value":"on","preset":"jobs","text":"Powers."}]})");
            st::usePolicy(g,powers);require_exit_msg(g.serverPowers,"powers on: the game starts with them");
            require_exit_msg(!g.serverVoice,"no voice setting: off");
            auto voiceOn=st::parsePolicy(doc.substr(0,doc.size()-2)+R"(,{"key":"voice","value":"on","preset":"off","text":"Proximity voice chat is on for players within 30 m."}]})");
            st::usePolicy(g,voiceOn);require_exit_msg(g.serverVoice&&voiceOn.text().find("30 m")!=std::string::npos,"voice on: launcher knows and join screen says so");
            auto voiceOff=st::parsePolicy(doc.substr(0,doc.size()-2)+R"(,{"key":"voice","value":"off","preset":"off","text":"Proximity voice chat is off on this server."}]})");
            st::usePolicy(g,voiceOff);require_exit_msg(!g.serverVoice,"voice off: not");}
        {   // the host's play style: a joiner's game follows it, the host's own game never does, and nothing is said about it twice
            st::Policy style;style.settings.push_back({"play_style","together+group_bosses=1","players","Play style: the host's."});
            launcher::Session guest;guest.group=launcher::Group::Join;guest.quickChat=true;st::usePolicy(guest,style);
            require_exit_msg(guest.choices.storyFinish=="together"&&guest.choices.storyEarly=="all"&&guest.choices.storyBosses&&guest.quickChat,"a joiner plays the host's style and keeps quick chat");
            launcher::Session host;host.group=launcher::Group::Host;host.choices.storyBosses=false;st::usePolicy(host,style);
            require_exit_msg(host.choices.storyFinish=="each"&&host.choices.storyEarly=="allow"&&!host.choices.storyBosses,"the host's own game uses the host's choices");
            st::Policy none;none.settings.push_back({"play_style","players","players","Play style: each player's own."});launcher::Session own;own.group=launcher::Group::Join;own.choices.storyBosses=true;st::usePolicy(own,none);
            require_exit_msg(own.choices.storyBosses&&own.choices.storyEarly=="allow","each player's own: nothing changes");}
        auto edit=[&](const std::string& from,const std::string& to){auto x=doc;auto at=x.find(from);require_exit_msg(at!=std::string::npos,"fixture");return x.replace(at,from.size(),to);};
        for(auto wrong:{edit("\"format\":1","\"format\":2"),edit("a1b2c3d4e5f6a7b8","a1b2]\\nx=y"),edit("a1b2c3d4e5f6a7b8","ab"),edit("\"preset\":\"public\"","\"preset\":\"club\""),
                        edit("\"key\":\"offer_builds\"","\"key\":\"offer_new\""),edit("Open to anyone.","Open\\u0007"),edit("\"value\":\"ask\"","\"value\":\"maybe\""),
                        edit("\"players\":{\"count\":2","\"players\":{\"count\":\"2\""),std::string("[]"),std::string("not json"),std::string()})
            rejects([&]{st::parsePolicy(wrong);});
        {   // A server with more rules than before is read; more than 1024 is refused.
            auto many=[&](int n){std::string x=doc.substr(0,doc.size()-2);for(int i=0;i<n;++i)x+=R"(,{"key":"k)"+std::to_string(i)+R"(","value":"on","preset":"on","text":"A rule."})";return x+"]}";};
            require_exit_msg(st::parsePolicy(many(60)).settings.size()==64&&st::parsePolicy(many(61)).settings.size()==65,"64 and 65 settings: read");
            rejects([&]{st::parsePolicy(many(1021));});}
        // Kept per server: two servers, two sets of choices; the launcher's own settings untouched; another server
        // starts from its defaults.
        std::string ini="[launcher]\nname=Porter\nplayer_id=78\n";
        ini=st::remember(ini,"a1b2c3d4e5f6a7b8",{"no","yes"});ini=st::remember(ini,"ffff0000ffff0000",{"yes","no"});ini=st::remember(ini,"a1b2c3d4e5f6a7b8",{"no","no"});
        auto mine=st::remembered(ini,p);require_exit_msg(mine.offerBuilds=="no"&&mine.offerOld=="no","this server's remembered choices");
        auto other=p;other.server="ffff0000ffff0000";require_exit_msg(st::remembered(ini,other).offerBuilds=="yes","another server's own choices");
        other.server="0000aaaa0000aaaa";require_exit_msg(st::remembered(ini,other).offerBuilds=="ask"&&st::remembered(ini,other).offerOld=="no","a server not seen before: its defaults");
        require_exit_msg(st::iniGet(ini,"launcher","name")=="Porter"&&ini.find("offer_builds=no\noffer_old=no\n")!=std::string::npos&&ini.find("offer_builds",ini.find("offer_old"))!=std::string::npos,"one line per choice per server");
        auto settings=launcher::settingsText(ini,{{"name","Fragile"},{"group_policy","public"}});
        require_exit_msg(st::iniGet(settings,"launcher","name")=="Fragile"&&st::iniGet(settings,"launcher","group_policy")=="public"&&st::iniGet(settings,"launcher","player_id")=="78"&&st::remembered(settings,p).offerBuilds=="no","saving the settings keeps the choices kept per server");
        rejects([&]{st::iniSet(ini,"launcher","name","a\nb");});
        require_exit_msg(st::remembered("[server-a1b2c3d4e5f6a7b8]\noffer_builds=maybe\n",p).offerBuilds=="ask","a remembered value that is no choice gives way to the server's");
        // The join, against answers given here: the rules read, the choices sent, the game started only when the server took them.
        struct Fake {std::map<std::string,st::Http> answers;std::vector<std::string> sent;bool reach=true;};
        auto fake=[](Fake& f){return st::Transport([&f](const std::string& method,const std::string& path,const st::Headers&,const std::string& body,st::Http& out){
            if(!f.reach){return false;}f.sent.push_back(method+" "+path+" "+body);auto a=f.answers.find(method+" "+path);if(a==f.answers.end())return false;out=a->second;return true;});};
        t.account="76561197960266962";
        {Fake f;f.answers["GET /w305419896/coop/policy"]={200,doc};f.answers["POST /w305419896/coop/choices"]={200,"{}"};
         f.answers["POST /w305419896/coop/notice-token"]={200,"{\"format\":1,\"token\":\"n0t1ce5\",\"expires\":1}"};
         auto j=st::join(t,fake(f),"[launcher]\nname=Porter\n",{});
         require_exit_msg(j.fetched==st::Fetch::Ok&&j.start&&j.choices.offerBuilds=="ask"&&j.raw==doc&&j.message.find("waits for your answer")!=std::string::npos,"the rules read, the server's defaults chosen, the game may start");
         require_exit_msg(f.sent.size()==3&&f.sent[1]=="POST /w305419896/coop/choices {\"player\":\"76561197960266962\",\"offer_builds\":\"ask\",\"offer_old\":\"no\"}","the choices sent for this account");
         // What the game is told: a notice token for the same account, into the game's config with strand_notices.
         require_exit_msg(f.sent[2]=="POST /w305419896/coop/notice-token {\"player\":\"76561197960266962\",\"colour\":\"auto\",\"relay_id\":\"77\",\"name\":\"Porter\"}"&&j.passes.noticeToken=="n0t1ce5","a notice token for this account");
         {launcher::Session g=launcher::groupJoin(v,0,me);st::useNoticeToken(g,j.passes);auto gc=mod::parseConfig(launcher::config(g));
          require_exit_msg(gc.strandNotices&&gc.strandToken=="n0t1ce5","the game's config reads its builds' states with it");require_exit_msg(gc.playerHud,"far players as HUD markers");require_exit_msg(gc.playerMap,"and shows the others on the map, through the server");require_exit_msg(gc.chat,"and has text chat, through the same token");require_exit_msg(gc.shareWorldCargo&&launcher::config(g).find("\"share_world_cargo\":true")!=std::string::npos,"and shares the lost cargo the game generates, through the same ledger");require_exit_msg(gc.caseLedger&&launcher::config(g).find("\"case_ledger\":true")!=std::string::npos,"and shares cargo through the server's case ledger (written, though the mod defaults to it), with the same token");require_exit_msg(gc.groupEnemies,"and the world's enemies");require_exit_msg(gc.groupRoads,"and roads paved together");require_exit_msg(gc.othersVehicles,"and shows the others' vehicles");require_exit_msg(gc.groupOrders,"and takes orders together");require_exit_msg(gc.groupTogether,"and credits deliveries made together");require_exit_msg(gc.groupPings,"and pings and likes");require_exit_msg(gc.playerStats,"and the server's player statistics");require_exit_msg(gc.travel,"and travel to another player, which the server's rule decides");require_exit_msg(gc.playerColours,"and each player's colour from the server");
          require_exit_msg(gc.offerStrand,"and offers the save's older strand while the server says yes to it");
          require_exit_msg(gc.serverWorld.empty(),"the save's structures stay unless the server's rules say otherwise");
          {auto own=g;own.serverWorld="a1b2c3d4e5f6a7b8";require_exit_msg(mod::parseConfig(launcher::config(own)).serverWorld=="a1b2c3d4e5f6a7b8","the server's world reaches its game");}
          {   // My character (docs/design/character-choice.md 3.9): written only for a pick that is not Sam, offered and allowed
           characters::setOfferedOverride({2,3,16});
           auto text=[&](const launcher::Session& x){return launcher::config(x);};
           auto has=[&](const launcher::Session& x,const char* what){return text(x).find(what)!=std::string::npos;};
           launcher::Session c=g;
           require_exit_msg(!has(c,"my_character")&&!has(c,"\"characters\"")&&!has(c,"show_characters"),"by default nothing about characters is written");
           c.choices.myCharacter="sam";require_exit_msg(!has(c,"my_character"),"Sam is the mod's default: nothing is written for him");
           c.choices.myCharacter="fragile";require_exit_msg(has(c,",\"my_character\":\"fragile\""),"an offered, allowed pick is written");
           c.choices.myCharacter="cliff";require_exit_msg(!has(c,"my_character"),"a character not offered is Sam (nothing written)");
           c.choices.myCharacter="nobody_at_all";require_exit_msg(!has(c,"my_character"),"an unknown key is Sam");
           c.choices.myCharacter="fragile";c.serverCharacters="porter,fragile_suit,sam";
           require_exit_msg(!has(c,"my_character")&&has(c,",\"characters\":\"porter,fragile_suit,sam\""),"a pick the server's list leaves out is Sam, and the rule goes to the game");
           c.choices.myCharacter="fragile_suit";require_exit_msg(has(c,"\"my_character\":\"fragile_suit\"")&&has(c,"\"characters\":\"porter,fragile_suit,sam\""),"a listed pick is written beside the rule");
           c.serverCharacters="recommended";c.choices.myCharacter="fragile";require_exit_msg(!has(c,"my_character"),"recommended: a character that is not recommended is Sam");
           c.choices.myCharacter="porter";require_exit_msg(has(c,"\"my_character\":\"porter\""),"recommended: a recommended one stays");
           c.serverCharacters="sam";require_exit_msg(!has(c,"my_character")&&has(c,"\"characters\":\"sam\""),"the server's sam: nobody changes");
           c.serverCharacters.clear();c.choices.showCharacters=false;require_exit_msg(has(c,",\"show_characters\":false"),"Show characters off is written");
           c.choices.showCharacters=true;require_exit_msg(!has(c,"show_characters"),"on is the mod's default: nothing is written");
           require_exit_msg(!has(c,"self_character"),"See myself as my character on is the mod's default: nothing is written");
           c.choices.selfCharacter=false;require_exit_msg(has(c,",\"self_character\":false"),"See myself as my character off is written");
           c.choices.selfCharacter=true;
           {launcher::Session solo;solo.choices.myCharacter="fragile";require_exit_msg(!launcher::config(solo).empty()&&launcher::config(solo).find("my_character")==std::string::npos,"outside group play nothing is written");}
           // the words when a pick is not kept
           require_exit_msg(launcher::resolveCharacter("sam","").note.empty()&&launcher::resolveCharacter("","sam").key=="sam","Sam: no note");
           require_exit_msg(launcher::resolveCharacter("fragile","").key=="fragile"&&launcher::resolveCharacter("fragile","").note.empty(),"kept: no note");
           require_exit_msg(launcher::resolveCharacter("cliff","").note.find("is not offered")!=std::string::npos&&launcher::resolveCharacter("zzz","").note.find("not known")!=std::string::npos,"not offered and unknown say so");
           {auto n=launcher::resolveCharacter("fragile","porter,sam").note;require_exit_msg(n.find("does not allow Fragile")!=std::string::npos&&n.find("appear as Sam")!=std::string::npos,"not allowed says so");}
           // the drop-down's list: Sam, the recommended, then the rest by label; the unusable greyed with their reason
           {auto list=launcher::characterEntries("porter,fragile_suit");
            require_exit_msg(list.size()==characters::count()&&list[0].key=="sam"&&list[0].usable,"the list: Sam first");
            std::string last;bool inRest=false;size_t usable=0;
            for(auto& e:list){if(e.usable)++usable;require_exit_msg(e.usable==e.why.empty(),"a reason exactly for the unusable");
                if(e.key!="sam"&&!e.recommended){if(inRest)require_exit_msg(last<=e.label,"the rest sorted by label");inRest=true;last=e.label;}
                else if(inRest)require_exit_msg(false,"Sam and the recommended come before the rest");}
            require_exit_msg(usable==3,"the usable entries are exactly the offered and allowed: Sam, Porter, Fragile (porter suit)");
            for(auto& e:list)if(e.key=="fragile")require_exit_msg(!e.usable&&e.why.find("does not allow")!=std::string::npos,"offered but not allowed: the server's reason");
            for(auto& e:list)if(e.key=="cliff")require_exit_msg(!e.usable&&e.why.find("not offered")!=std::string::npos,"not offered: its reason");
            size_t all=0;for(auto& e:launcher::characterEntries(""))all+=e.usable;require_exit_msg(all==4,"no rule: the offered ones (and Sam)");}
           // saved in launcher.ini and read back; the host's style does not touch it
           {launcher::GroupChoices k;k.myCharacter="fragile";k.showCharacters=false;std::string ini;
            for(auto& kv:launcher::groupChoicesPairs(k))ini=st::iniSet(ini,"launcher",kv.first,kv.second);
            auto back=launcher::groupChoicesFromIni(ini);require_exit_msg(back.myCharacter=="fragile"&&!back.showCharacters,"the choice is saved and read back");
            auto fresh=launcher::groupChoicesFromIni("[launcher]\nmy_character=Not A Key\n");require_exit_msg(fresh.myCharacter=="sam"&&fresh.showCharacters,"a bad saved key and a missing one are the defaults");
            launcher::advice::Set mine{back,false};
            for(auto style:{launcher::advice::Style::Story,launcher::advice::Style::Together,launcher::advice::Style::Own}){auto after=launcher::advice::apply(style,mine);require_exit_msg(after.choices.myCharacter=="fragile"&&!after.choices.showCharacters,"a style never sets the character");}
            auto followed=launcher::advice::follow("together+my_character=sam+show_characters=1",mine);require_exit_msg(followed.choices.myCharacter=="fragile"&&!followed.choices.showCharacters,"the host's rule never sets the character");}
           // the server's rule reaches the config as the server wrote it; all and absent write nothing
           {launcher::Session x=g;auto with=[&](const char* value){st::Policy q;q.settings.push_back({"characters",value,"all","Characters."});st::usePolicy(x,q);return x.serverCharacters;};
            require_exit_msg(with("porter,sam")=="porter,sam"&&has(x,"\"characters\":\"porter,sam\""),"the rule from the policy answer reaches the game's config");
            require_exit_msg(with("recommended")=="recommended"&&with("sam")=="sam"&&with("fragile,porter")=="fragile,porter","recommended, sam and a list");
            require_exit_msg(with("all").empty()&&!has(x,"\"characters\""),"all: nothing is written");
            require_exit_msg(with("porter,nobody_at_all").empty(),"a word this launcher cannot read is left out");
            st::Policy none;st::usePolicy(x,none);require_exit_msg(x.serverCharacters.empty(),"a server without the rule (older): nothing is written");}
           characters::clearOfferedOverride();}
          auto bare=mod::parseConfig(launcher::config(launcher::groupJoin(v,0,me)));require_exit_msg(bare.groupPings&&!bare.groupOrders&&!bare.groupTogether,"without a token: pings through the relay, no orders or deliveries together");require_exit_msg(!bare.chat&&!bare.caseLedger&&!bare.strandNotices&&!bare.offerStrand&&bare.strandToken.empty(),"without a token: no strand notices, nothing offered");require_exit_msg(!bare.playerStats,"without a token: no player statistics");require_exit_msg(!bare.travel,"without a token: no travel");require_exit_msg(!bare.playerColours,"without a token: no player colours");
          auto host=h;st::useNoticeToken(host,j.passes);auto hc2=mod::parseConfig(launcher::config(host));require_exit_msg(hc2.offerStrand&&hc2.strandNotices&&hc2.buildReceived,"the host's game the same");
          // Quick chat (hold X): the player's own setting, off by default, written only beside chat (it needs it).
          require_exit_msg(!launcher::Session{}.quickChat&&!gc.quickChat&&!hc2.quickChat&&launcher::config(g).find("quick_chat")==std::string::npos,"no quick chat unless the player turns it on");
          {auto on=g;on.quickChat=true;auto hon=host;hon.quickChat=true;require_exit_msg(mod::parseConfig(launcher::config(on)).quickChat&&mod::parseConfig(launcher::config(hon)).quickChat,"quick chat for a joiner and a host who turned it on");
           auto none=launcher::groupJoin(v,0,me);none.quickChat=true;auto nc=mod::parseConfig(launcher::config(none));require_exit_msg(!nc.chat&&!nc.quickChat,"without a token: no chat, so no quick chat");
           auto solo=launcher::Session{};solo.quickChat=true;require_exit_msg(launcher::config(solo).find("quick_chat")==std::string::npos,"not outside group play");}}
         // A server that gives none (an older one, or one that refuses): the game starts all the same, without them.
         {Fake o;o.answers=f.answers;o.answers.erase("POST /w305419896/coop/notice-token");auto k=st::join(t,fake(o),"",{});
          require_exit_msg(k.start&&k.passes.noticeToken.empty()&&o.sent.size()==3,"no notice token: joined all the same");
          Fake bad;bad.answers=f.answers;bad.answers["POST /w305419896/coop/notice-token"]={200,"{\"token\":\"a b\"}"};require_exit_msg(st::join(t,fake(bad),"",{}).passes.noticeToken.empty(),"a token that is none: not taken");
          require_exit_msg(!st::join(t,fake(f),"",{},false).passes.noticeToken.size(),"the choices only (My strand): no new token");}
         require_exit_msg(st::remembered(j.ini,p).offerBuilds=="ask"&&st::iniGet(j.ini,"launcher","name")=="Porter","and remembered for this server");
         Fake g;g.answers=f.answers;auto k=st::join(t,fake(g),"[server-a1b2c3d4e5f6a7b8]\noffer_builds=no\noffer_old=yes\n",{"","no"});
         require_exit_msg(k.start&&k.choices.offerBuilds=="no"&&k.choices.offerOld=="no"&&g.sent[1].find("\"offer_builds\":\"no\",\"offer_old\":\"no\"")!=std::string::npos,"the remembered choices, with what is given over them");
         Fake r;r.answers=f.answers;r.answers["POST /w305419896/coop/choices"]={403,"{\"status\":\"403\",\"code\":403,\"message\":\"this world has all its players\"}"};
         auto refused=st::join(t,fake(r),"",{});
         require_exit_msg(refused.fetched==st::Fetch::Ok&&!refused.start&&refused.message.find("this world has all its players")!=std::string::npos,"choices the server does not take: the game is not started");
         Fake n;n.answers=f.answers;auto none=t;none.account.clear();require_exit_msg(!st::join(none,fake(n),"",{}).start&&n.sent.size()==1,"no account known: nothing sent, nothing started");
         Fake w;w.answers=f.answers;require_exit_msg(!st::join(t,fake(w),"",{"maybe",""}).start&&w.sent.size()==1,"no choice that is not one");}
        {Fake f;f.answers["GET /w305419896/coop/policy"]={404,"{}"};f.answers["GET /w305419896/gate/e/getVersion"]={401,"{}"};
         auto j=st::join(t,fake(f),"",{});require_exit_msg(j.fetched==st::Fetch::Old&&j.start&&f.sent.size()==2&&j.message.find("shares what every player builds")!=std::string::npos,"an older server: said so, joined with its defaults, nothing sent");}
        {Fake f;f.answers["GET /w305419896/coop/policy"]={404,"{}"};f.answers["GET /w305419896/gate/e/getVersion"]={404,"{}"};
         auto j=st::join(t,fake(f),"",{});require_exit_msg(j.fetched==st::Fetch::WrongKey&&!j.start,"a server that does not know the group's key: not joined");}
        {Fake f;f.reach=false;auto j=st::join(t,fake(f),"",{});require_exit_msg(j.fetched==st::Fetch::Unreachable&&!j.start&&j.message.find("did not answer")!=std::string::npos,"no server: not joined");}
        for(auto body:{std::string("garbage"),edit("\"format\":1","\"format\":3")}){Fake f;f.answers["GET /w305419896/coop/policy"]={200,body};
            auto j=st::join(t,fake(f),"",{});require_exit_msg(j.fetched==st::Fetch::Bad&&!j.start,"an answer this launcher cannot read: not joined");}
        {Fake f;f.answers["GET /w305419896/coop/policy"]={500,"{}"};require_exit_msg(st::join(t,fake(f),"",{}).fetched==st::Fetch::Bad,"a server error is not an older server");}
        // Who he sees on the relay: his choice and his friend list, read and changed (the body the server takes).
        {Fake f;f.answers["GET /w305419896/coop/friends?player=76561197960266962"]={200,R"({"format":1,"player":"zygo_x","known":true,"show_others":"friends","friends":[{"key":"ed25519-)"+std::string(64,'a')+R"(","id":"zygo_y","short":"aaaa aaaa aaaa aaaa","known":true,"name":"Bea"},{"key":"cy","id":"zygo_z","short":"","known":false,"name":""}]})"};
         st::Friends got;std::string why;require_exit_msg(st::fetchFriends(t,fake(f),got,why)&&got.show=="friends"&&got.list.size()==2&&got.list[0].text()=="Bea  aaaa aaaa aaaa aaaa"&&got.list[1].text()=="(not seen here yet)  cy","the friend list read");
         f.answers["POST /w305419896/coop/friends"]=f.answers["GET /w305419896/coop/friends?player=76561197960266962"];
         require_exit_msg(st::changeFriends(t,fake(f),{"aaaa aaaa aaaa aaaa"},{"cy"},"nobody",got,why)&&f.sent.back()=="POST /w305419896/coop/friends {\"player\":\"76561197960266962\",\"add\":[\"aaaa aaaa aaaa aaaa\"],\"remove\":[\"cy\"],\"show_others\":\"nobody\"}","a change sent");
         require_exit_msg(st::changeFriends(t,fake(f),{},{},"default",got,why)&&f.sent.back()=="POST /w305419896/coop/friends {\"player\":\"76561197960266962\",\"show_others\":\"default\"}","the choice alone");
         f.answers["POST /w305419896/coop/friends"]={403,R"({"status":"403","code":403,"message":"no player of this world has the key aaaa aaaa aaaa aaaa"})"};
         require_exit_msg(!st::changeFriends(t,fake(f),{"aaaa aaaa aaaa aaaa"},{},"",got,why)&&why=="no player of this world has the key aaaa aaaa aaaa aaaa","the server's reason");
         f.answers["GET /w305419896/coop/friends?player=76561197960266962"]={200,R"({"format":1,"show_others":"some","friends":[]})"};require_exit_msg(!st::fetchFriends(t,fake(f),got,why),"a choice that is none: not read");
         f.answers["GET /w305419896/coop/friends?player=76561197960266962"]={404,"{}"};require_exit_msg(!st::fetchFriends(t,fake(f),got,why)&&why.find("before them")!=std::string::npos,"an older server");
         require_exit_msg(st::shortKeyText("A1B2C3D4 e5f6-a7b8")=="a1b2 c3d4 e5f6 a7b8"&&st::shortKeyText("a1b2 c3d4 e5f6 a7b")==""&&st::shortKeyText("g1b2 c3d4 e5f6 a7b8")=="","short keys as typed");}
        // What he has there, and his offer or withdrawal.
        {Fake f;f.answers["GET /w305419896/coop/mine?player=76561197960266962"]={200,R"({"format":1,"objects":[{"id":"lAAAA","type":"l","kind":"ladder","area":226,"state":"held","waiting_for":"you","held":"member","held_text":"only members build on this server","likes":0},{"id":"eBBBB","kind":"cairn","area":5,"state":"shared","likes":1}]})"};
         f.answers["GET /w305419896/coop/me?player=76561197960266962"]={200,R"({"known":true,"shared":1,"held":{"member":1,"limit":2},"likes":1})"};
         f.answers["POST /w305419896/coop/withdraw"]={200,R"({"remnants":1,"removed":2})"};f.answers["POST /w305419896/coop/offer"]={403,R"({"message":"lAAAA stays held: only members build on this server"})"};
         std::vector<st::Object> list;std::string why;st::Me m;
         require_exit_msg(st::fetchMine(t,fake(f),list,why)&&list.size()==2&&list[0].text()=="ladder  area 226  held: only members build on this server (then your answer)  0 likes  (lAAAA)"&&list[1].text()=="cairn  area 5  shared  1 like  (eBBBB)","the rows of the strand view");
         require_exit_msg(st::fetchMe(t,fake(f),m,why)&&m.held==3&&m.text().find("1 shared")!=std::string::npos,"what they have there");
         std::string result;require_exit_msg(st::act(t,fake(f),"withdraw","",result)&&result=="Withdrawn: 2 removed, 1 stay as remnants."&&f.sent.back()=="POST /w305419896/coop/withdraw {\"player\":\"76561197960266962\",\"all\":true}","withdraw all of their objects");
         require_exit_msg(!st::act(t,fake(f),"offer","lAAAA",result)&&result=="Refused: lAAAA stays held: only members build on this server."&&f.sent.back().find("\"object\":\"lAAAA\"")!=std::string::npos,"a refusal in the server's words");
         rejects([&]{st::act(t,fake(f),"remove-player","",result);});
         f.answers["GET /w305419896/coop/mine?player=76561197960266962"]={404,"{}"};require_exit_msg(!st::fetchMine(t,fake(f),list,why)&&why.find("before the launcher")!=std::string::npos,"an older server has no list");}
        // HTTP in and out.
        require_exit_msg(st::request(t,"POST","/w1/coop/offer",{},"{}")=="POST /w1/coop/offer HTTP/1.1\r\nHost: 127.0.0.1:49103\r\nContent-Type: application/json\r\nContent-Length: 2\r\nConnection: close\r\n\r\n{}","the request");
        require_exit_msg(st::request(t,"GET","/w1/coop/me",{{"X-Coop-Key","ab"}},"")=="GET /w1/coop/me HTTP/1.1\r\nHost: 127.0.0.1:49103\r\nX-Coop-Key: ab\r\nContent-Type: application/json\r\nContent-Length: 0\r\nConnection: close\r\n\r\n","a signed request's headers");
        st::Http got;require_exit_msg(st::parseResponse("HTTP/1.1 403 Forbidden\r\nContent-Type: application/json\r\nContent-Length: 2\r\n\r\n{}",got)&&got.status==403&&got.body=="{}","an answer");
        for(auto wrong:{"HTTP/1.1 200 OK\r\n\r\n{}","HTTP/1.1 200 OK\r\nContent-Length: 3\r\n\r\n{}","HTTP/1.1 200 OK\r\nContent-Length: 2\r\nNoColonLine\r\n\r\n{}","HTTP/1.1 200 OK\r\nX-A: 1\r\nx-a: 2\r\nContent-Length: 2\r\n\r\n{}","HTTP/1.1 2x0 OK\r\nContent-Length: 2\r\n\r\n{}",
                        "HTTP/1.1 200 OK\r\nContent-Length: 2\r\nContent-Length: 2\r\n\r\n{}",""})require_exit_msg(!st::parseResponse(wrong,got),"an answer in no form this launcher reads");
        require_exit_msg(st::parseResponse("HTTP/1.0 200 OK\r\nContent-Length: 2\r\n\r\n{}",got)&&got.status==200,"an HTTP/1.0 answer with its length");
        // A server that takes keys: every call signed with this install's key and checked as the server checks it, the
        // choices for the key's account, the game's passes taken; the secret half never in a request.
        namespace wid=world::identity;auto keys=wid::makeKeys();const std::string acct=wid::account(keys.pub);
        auto keyedDoc=[&](){auto x=edit("\"preset\":\"public\",","\"preset\":\"public\",\"time\":"+std::to_string(int64_t(std::time(nullptr))+1000)+",");auto at=x.rfind("]}");
            return x.replace(at,2,R"(,{"key":"identity","value":"keys","preset":"keys","text":"Players are known by the key their launcher made."}]})");};
        struct Server {wid::Checker checker;std::map<std::string,st::Http> answers;std::vector<std::string> sent,signers;bool refuseTicket=false,otherRelayId=false,keysOnly=true;};
        auto server=[&](Server& sv){return st::Transport([&sv,&keys](const std::string& method,const std::string& path,const st::Headers& headers,const std::string& body,st::Http& out){
            std::map<std::string,std::string> h;std::string all=method+" "+path+" "+body;
            for(auto& x:headers){std::string n=x.first;for(auto& c:n)c=char(std::tolower(static_cast<unsigned char>(c)));h[n]=x.second;all+=" "+x.first+": "+x.second;}
            sv.sent.push_back(all);
            std::string who,why;auto r=sv.checker.check(h,method,path,body,"a1b2c3d4e5f6a7b8",int64_t(std::time(nullptr))+1000,who,why);
            sv.signers.push_back(r==wid::Checker::Result::Ok?who:r==wid::Checker::Result::Bad?"bad":"");
            if(path.find("/coop/policy")!=std::string::npos){auto a=sv.answers.find("policy");out=a->second;return true;}
            if(r==wid::Checker::Result::Bad||(sv.keysOnly&&r!=wid::Checker::Result::Ok)){out={401,"{\"message\":\"this server takes signed calls from the launcher\"}"};return true;}
            if(path.find("/coop/choices")!=std::string::npos){out={200,"{}"};return true;}
            if(path.find("/coop/ticket")!=std::string::npos){out=sv.refuseTicket?st::Http{403,"{\"message\":\"this world has all its players\"}"}:st::Http{200,"{\"format\":1,\"ticket\":\"9f8e7d6c5b4a39281706f5e4d3c2b1a0\"}"};return true;}
            if(path.find("/coop/notice-token")!=std::string::npos){out={200,"{\"format\":1,\"token\":\"k3yedn0tice\"}"};return true;}
            if(path.find("/coop/relay-token")!=std::string::npos){out={200,"{\"format\":1,\"token\":\"0a1b2c3d4e5f6071\",\"relay_id\":"+std::to_string(wid::relayId(keys.pub)+(sv.otherRelayId?1:0))+"}"};return true;}
            return false;});};
        auto u=t;u.account="76561197960266962";u.keys=&keys;
        {Server sv;sv.answers["policy"]={200,keyedDoc()};auto j=st::join(u,server(sv),"",{});
         require_exit_msg(j.fetched==st::Fetch::Ok&&j.keyed&&j.start&&j.target.account==acct&&j.target.sign,"a server that takes keys: joined as the key's account");
         require_exit_msg(j.passes.ticket=="9f8e7d6c5b4a39281706f5e4d3c2b1a0"&&j.passes.relayToken=="0a1b2c3d4e5f6071"&&j.passes.relayId==wid::relayId(keys.pub),"the game's ticket and relay token, for the relay id of the key");
         require_exit_msg(sv.sent.size()==5&&sv.signers[1]==acct&&sv.signers[2]==acct&&sv.signers[3]==acct&&sv.signers[4]==acct&&sv.sent[1].find("\"player\":\""+acct+"\"")!=std::string::npos,"every call signed by the key, for its own account, on the server's clock");
         require_exit_msg(j.passes.noticeToken=="k3yedn0tice"&&sv.sent[4].find("/coop/notice-token")!=std::string::npos,"and a notice token for its game, signed too");
         bool leaked=false;for(auto& x:sv.sent)leaked|=x.find(wid::hex(keys.seed))!=std::string::npos;require_exit_msg(!leaked,"the secret half of the key is never sent");
         require_exit_msg(j.policy.text().find("knows players by their keys")!=std::string::npos,"the rules say players are known by their keys");
         launcher::Session g=launcher::groupJoin(v,0,me);st::usePasses(g,j.passes);auto gc=mod::parseConfig(launcher::config(g));
         require_exit_msg(gc.onlineServer.find("/t/9f8e7d6c5b4a39281706f5e4d3c2b1a0/auth/ds")!=std::string::npos&&gc.relayKey=="0a1b2c3d4e5f6071"&&gc.playerId==wid::relayId(keys.pub),"the game's config takes the passes");}
        {Server sv;sv.answers["policy"]={200,keyedDoc()};sv.refuseTicket=true;auto j=st::join(u,server(sv),"",{});
         require_exit_msg(j.keyed&&!j.start&&j.message.find("no sign-in ticket")!=std::string::npos&&j.message.find("all its players")!=std::string::npos,"no ticket: the game is not started");}
        {Server sv;sv.answers["policy"]={200,keyedDoc()};sv.otherRelayId=true;require_exit_msg(!st::join(u,server(sv),"",{}).start,"a server that names another relay id for the key: not joined");}
        {Server sv;sv.answers["policy"]={200,keyedDoc()};auto nokey=u;nokey.keys=nullptr;auto j=st::join(nokey,server(sv),"",{});
         require_exit_msg(!j.start&&sv.sent.size()==1&&j.message.find("has none")!=std::string::npos,"no key: nothing sent, not joined");}
        {Server sv;sv.answers["policy"]={200,doc};sv.keysOnly=false;auto j=st::join(u,server(sv),"",{});
         require_exit_msg(j.start&&!j.keyed&&j.target.account=="76561197960266962"&&!j.target.sign&&j.passes.ticket.empty()&&sv.signers[1].empty(),"a server without keys: as before, unsigned, no passes");}
        {Server sv;sv.answers["policy"]={200,keyedDoc()};st::Passes p;bool k2=false;std::string why;auto host=u;
         require_exit_msg(st::hostPasses(host,server(sv),1,p,k2,why)&&k2&&p.ticket.size()==32&&host.account==acct&&p.noticeToken=="k3yedn0tice","the host's own game takes its passes too, and a notice token");
         Server old;old.answers["policy"]={200,doc};old.keysOnly=false;st::Passes q;auto h2=u;require_exit_msg(st::hostPasses(h2,server(old),1,q,k2,why)&&!k2&&q.ticket.empty()&&q.noticeToken=="k3yedn0tice","a host server without keys: no passes, a notice token");
         Fake nobody;nobody.reach=false;auto h3=u;require_exit_msg(!st::hostPasses(h3,fake(nobody),2,q,k2,why)&&why.find("did not answer")!=std::string::npos,"a host server that does not start: said so");}
        // The host's own stale server: an earlier start's server keeps the port with another key (the new key's paths 404), so the
        // host is refused about his own group. It is replaced once; the server that then answers gives the passes.
        {Server sv;sv.answers["policy"]={200,keyedDoc()};st::Passes p;bool k2=false;std::string why;auto h=u;
         struct Stale {bool replaced=false;int calls=0;};Stale stale;
         // Transport that answers as a server of another key until replace() has run, then as sv.
         auto good=server(sv);
         st::Transport staleFirst=[&](const std::string& m,const std::string& path,const st::Headers& hd,const std::string& b,st::Http& out){
             if(!stale.replaced){out={404,"{}"};return true;}return good(m,path,hd,b,out);};
         require_exit_msg(st::hostPassesOwn(h,staleFirst,1,p,k2,why,nullptr,[&]{++stale.calls;stale.replaced=true;return true;})&&stale.calls==1&&k2&&p.ticket.size()==32,"the host's stale server is replaced and his game takes its passes");
         Stale none;auto h2=u;st::Passes q;std::string w2;
         st::Transport always=[&](const std::string&,const std::string&,const st::Headers&,const std::string&,st::Http& out){out={404,"{}"};return true;};
         require_exit_msg(!st::hostPassesOwn(h2,always,1,q,k2,w2,nullptr,[&]{++none.calls;return true;})&&none.calls==1&&w2.find("Close it")!=std::string::npos&&w2.find("Ask the host")==std::string::npos,"a replacement that does not help: one try, then it says what to do (the host is not told to ask the host)");
         auto h3=u;require_exit_msg(!st::hostPassesOwn(h3,always,1,q,k2,w2,nullptr,[&]{return false;})&&none.calls==1&&w2.find("Close it")!=std::string::npos,"nothing of ours to stop: said so, no second try");
         auto h4=u;require_exit_msg(!st::hostPassesOwn(h4,always,1,q,k2,w2,nullptr,nullptr)&&w2.find("Close it")!=std::string::npos,"no replacement offered: said so");
         Fake nobody;nobody.reach=false;auto h5=u;Stale s5;require_exit_msg(!st::hostPassesOwn(h5,fake(nobody),2,q,k2,w2,nullptr,[&]{++s5.calls;return true;})&&s5.calls==0,"a server that does not answer is not replaced (only a wrong key is)");}
        // The server owner (owner.h): only the host who started the server with this key; every owner call signed with
        // it on the server's clock, also on a server without player keys; the lists, the actions and the refusals.
        namespace ow=launcher::owner;auto withKey=[&]{auto x=t;x.keys=&keys;return x;};
        {launcher::Session hs=h;hs.ownerKey=wid::hex(keys.pub);require_exit_msg(ow::available(hs,keys),"the host who gave the server their key is its owner");
         auto otherKeys=wid::makeKeys();require_exit_msg(!ow::available(hs,otherKeys),"another key is not the owner");
         launcher::Session js=launcher::groupJoin(v,0,me);js.ownerKey=hs.ownerKey;require_exit_msg(!ow::available(js,keys),"a joiner is never the owner");
         launcher::Session pair;pair.ownerKey=hs.ownerKey;require_exit_msg(!ow::available(pair,keys),"nor a two-player session");
         launcher::Session none=h;require_exit_msg(!ow::available(none,keys),"nor a host whose server has no owner key");}
        struct Owned {wid::Checker checker;std::string policy;std::vector<std::string> sent,signers;std::vector<std::array<std::string,3>> queue;bool refuse=false,old=false;};
        const std::string players=R"({"format":1,"players":[{"id":"zygo_ann","name":"Ann","known":true,"member":false,"key":"a1b2 c3d4 e5f6 a7b8","likes":4,"offer_builds":"","offer_old":"","shared":3,"waiting":2,"kept":1,"held":1,"remnants":2,"imported":0},)"
                                  R"({"id":"zygo_far","name":"Far · North","known":false,"member":false,"key":"","likes":0,"offer_builds":"","offer_old":"","shared":0,"waiting":0,"kept":0,"held":0,"remnants":0,"imported":5}]})";
        auto owned=[&](Owned& o){return st::Transport([&o,&acct,players](const std::string& method,const std::string& path,const st::Headers& headers,const std::string& body,st::Http& out){
            if(path.find("/coop/policy")!=std::string::npos){out={200,o.policy};return true;}
            std::map<std::string,std::string> hd;for(auto& x:headers){std::string n=x.first;for(auto& c:n)c=char(std::tolower(static_cast<unsigned char>(c)));hd[n]=x.second;}
            std::string who,why;auto r=o.checker.check(hd,method,path,body,"a1b2c3d4e5f6a7b8",int64_t(std::time(nullptr))+1000,who,why);
            o.sent.push_back(method+" "+path+" "+body);o.signers.push_back(r==wid::Checker::Result::Ok?who:"");
            if(r!=wid::Checker::Result::Ok){out={401,"{\"message\":\"the owner's calls are signed with the owner's key\"}"};return true;}
            if(who!=acct||o.refuse){out={403,"{\"message\":\"only the owner's key does this\"}"};return true;}
            if(path.find("/coop/owner/players")!=std::string::npos){out={200,players};return true;}
            if(path.find("/coop/owner/review")!=std::string::npos&&method=="GET"){
                std::string list;for(auto& q:o.queue)list+=std::string(list.empty()?"":",")+R"({"id":")"+q[0]+R"(","creator":")"+q[1]+R"(","name":"Ann","type":"l","kind":"ladder","area":226,"updated":5,"held":"","waiting_for":")"+q[2]+"\"}";
                out={200,"{\"format\":1,\"waiting\":["+list+"]}"};return true;}
            if(path.find("/coop/owner/review")!=std::string::npos){
                auto in=json::parse(body);for(size_t i=0;i<o.queue.size();++i)if(o.queue[i][0]==in.get("reject").string()||o.queue[i][0]==in.get("accept").string()){o.queue.erase(o.queue.begin()+long(i));break;}
                out={200,"{\"accepted\":1,\"rejected\":1}"};return true;}
            if(path.find("/coop/owner/reports")!=std::string::npos&&method=="GET"){if(o.old)out={404,"{}"};else out={200,R"({"format":1,"reports":[{"id":"r2","player":"zygo_ann","name":"Ann","why":"words","first":1,"last":2,"by":["Bea","Cy"],"said":["one","two"]},{"id":"r1","job":"abcdefghjkm2","name":"Hill","author":"Ann","why":"broken","first":1,"last":1,"by":["Bea"]}]})"};return true;}
            if(path.find("/coop/owner/reports")!=std::string::npos||path.find("/coop/owner/ban")!=std::string::npos||path.find("/coop/job-remove")!=std::string::npos){out={200,"{\"done\":true}"};return true;}
            if(path.find("/coop/owner/remove-player")!=std::string::npos){out={200,"{\"removed\":9}"};return true;}
            if(path.find("/coop/owner/member")!=std::string::npos){out={200,"{\"players\":[]}"};return true;}
            if(path.find("/coop/owner/policy")!=std::string::npos){out={200,o.policy};return true;}
            return false;});};
        // A server without player keys (friends): the owner's calls are signed all the same, on the server's clock.
        const std::string friendsDoc=edit("\"preset\":\"public\",","\"preset\":\"public\",\"name\":\"North\",\"time\":"+std::to_string(int64_t(std::time(nullptr))+1000)+",");
        {Owned o;o.policy=friendsDoc;o.queue={{"lA1","zygo_ann","owner"},{"lA2","zygo_ann","owner"},{"lA3","zygo_ann","builder"},{"lB1","zygo_bob","owner"}};
         auto ot=t;ot.keys=&keys;st::Policy pol;std::string why;
         require_exit_msg(ow::connect(ot,owned(o),pol,why)&&ot.sign&&ot.server=="a1b2c3d4e5f6a7b8","the owner's target signs, also where players' calls are not signed");
         ow::View view;require_exit_msg(ow::fetch(ot,owned(o),view,why)&&view.name=="North"&&view.players.size()==2&&view.waiting.size()==4,"the players and the review queue read");
         require_exit_msg(o.signers.size()==3&&o.signers[0]==acct&&o.signers[1]==acct&&o.signers[2]==acct,"every owner call signed by the key on the server's clock");
         require_exit_msg(view.reportsWhy.empty()&&view.reports.size()==2&&view.reports[0].text()=="Player  Ann:  what they write, told by 2  (zygo_ann)"&&view.reports[1].text()=="Job  Hill by Ann:  cannot be finished, told by 1  (abcdefghjkm2)","what players told the owner");
         require_exit_msg(view.reports[0].detail().find("Told by Bea, Cy.")==0&&view.reports[0].detail().find("  two")!=std::string::npos&&view.reports[1].detail()=="Told by Bea.","who said so, and the words");
         {o.old=true;ow::View v;require_exit_msg(ow::fetch(ot,owned(o),v,why)&&v.reportsWhy.find("before v0.7.0")!=std::string::npos&&v.reports.empty()&&v.players.size()==2,"a server that takes no reports: the rest is there");o.old=false;}
         {auto d=ow::act(ot,owned(o),{"ban","zygo_ann","yes","",{}});require_exit_msg(d.ok&&o.sent.back()=="POST /w305419896/coop/owner/ban {\"player\":\"zygo_ann\",\"ban\":\"yes\"}","ban a player");
          d=ow::act(ot,owned(o),{"dealt","r2","","",{}});require_exit_msg(d.ok&&o.sent.back()=="POST /w305419896/coop/owner/reports {\"done\":\"r2\"}","a report dealt with");
          d=ow::act(ot,owned(o),{"hide-job","abcdefghjkm2","","",{}});require_exit_msg(d.ok&&o.sent.back()=="POST /w305419896/coop/job-remove {\"id\":\"abcdefghjkm2\"}"&&o.signers.back()==acct,"a job off the list, signed too");}
         require_exit_msg(view.players[0].text()=="Ann  [a1b2 c3d4 e5f6 a7b8]  not a member  shared 3, waiting 2, held 1, kept 1, remnants 2; 4 likes  (zygo_ann)"
               &&view.players[1].text()=="Far \xC2\xB7 North  from linked servers: 5 objects  (zygo_far)","a player's row: key short, counts and likes; a builder from a linked server by their home");
         require_exit_msg(view.waiting[2].text()=="ladder  area 226  by Ann  waits for its builder's answer  (lA3)"&&view.waiting[0].text()=="ladder  area 226  by Ann  waits for you  (lA1)","a waiting object's row");
         auto done=ow::act(ot,owned(o),{"reject-player","zygo_ann","","",{}});
         require_exit_msg(done.ok&&done.message.find("Rejected 2 objects")!=std::string::npos&&o.queue.size()==2&&o.queue[0][0]=="lA3"&&o.queue[1][0]=="lB1","rejecting all of one player: theirs that wait for the owner, nobody else's, not what waits for them");
         done=ow::act(ot,owned(o),{"member","zygo_ann","yes","",{}});
         require_exit_msg(done.ok&&o.sent.back()=="POST /w305419896/coop/owner/member {\"player\":\"zygo_ann\",\"member\":\"yes\"}","make a member");
         done=ow::act(ot,owned(o),{"remove","zygo_ann","","",{}});
         require_exit_msg(done.ok&&done.message.find("Removed 9 objects")!=std::string::npos&&done.message.find("Their account stays")!=std::string::npos&&o.sent.back().find("remove-player {\"player\":\"zygo_ann\"}")!=std::string::npos,"remove a player's objects");
         done=ow::act(ot,owned(o),{"accept","lB1","","",{}});require_exit_msg(done.ok&&o.sent.back().find("review {\"accept\":\"lB1\"}")!=std::string::npos,"accept one");
         done=ow::act(ot,owned(o),{"accept-player","zygo_bob","","",{}});require_exit_msg(done.ok&&o.sent.back().find("review {\"accept_player\":\"zygo_bob\"}")!=std::string::npos,"accept all of a player");
         done=ow::act(ot,owned(o),{"policy","","","friends",{"limit=5","withdrawal=stay"}});
         require_exit_msg(done.ok&&o.sent.back().find("policy {\"preset\":\"friends\",\"set\":[\"limit=5\",\"withdrawal=stay\"]}")!=std::string::npos,"the rules changed");
         for(auto wrong:std::vector<ow::Action>{{"ban","zygo_ann","","",{}},{"ban","","yes","",{}},{"dealt","","","",{}},{"member","zygo_ann","maybe","",{}},{"remove","","","",{}},{"policy","","","",{}},{"accept","x","yes","",{}}}){
             auto before=o.sent.size();require_exit_msg(!ow::act(ot,owned(o),wrong).ok&&o.sent.size()==before,"not an action of the owner's: nothing sent");}
         auto report=ow::run(withKey(),owned(o),{"list","","","",{}});
         require_exit_msg(report.get("ok").boolean()&&report.get("name").string()=="North"&&report.get("players").items().size()==2&&report.get("waiting").items().size()==1&&report.get("policy").get("server").string()=="a1b2c3d4e5f6a7b8","the report without a window");
         // Refused: the server's words, and nothing reported as done.
         o.refuse=true;done=ow::act(ot,owned(o),{"member","zygo_ann","no","",{}});
         require_exit_msg(!done.ok&&done.message=="Refused: only the owner's key does this.","a refusal in the server's words");
         require_exit_msg(!ow::act(ot,owned(o),{"reject-player","zygo_ann","","",{}}).ok&&!ow::act(ot,owned(o),{"policy","","","public",{}}).ok,"no refused action is reported as done");
         report=ow::run(withKey(),owned(o),{"remove","zygo_ann","","",{}});require_exit_msg(!report.get("ok").boolean()&&report.get("message").string().find("Refused")!=std::string::npos,"a refused report");
         auto nokey=t;nokey.keys=nullptr;require_exit_msg(!ow::connect(nokey,owned(o),pol,why)&&why.find("no player key")!=std::string::npos,"no key: not the owner");
         Fake older;older.answers["GET /w305419896/coop/policy"]={404,"{}"};older.answers["GET /w305419896/gate/e/getVersion"]={401,"{}"};
         auto ot2=t;ot2.keys=&keys;require_exit_msg(!ow::connect(ot2,fake(older),pol,why)&&why.find("from before the owner's calls")!=std::string::npos,"an older server: said so");}
        // The lists, strictly; what removal means, in the server's own rule.
        rejects([&]{ow::parsePlayers("[]");});rejects([&]{ow::parsePlayers("{\"format\":2,\"players\":[]}");});rejects([&]{ow::parsePlayers("{\"format\":1,\"players\":[{\"id\":\"\"}]}");});
        rejects([&]{ow::parsePlayers("{\"format\":1,\"players\":[{\"id\":\"zygo_a\",\"shared\":\"3\"}]}");});rejects([&]{ow::parsePlayers("{\"format\":1,\"players\":[{\"id\":\"zygo_a\\u0007\"}]}");});
        rejects([&]{ow::parseWaiting("{\"format\":1,\"waiting\":[{\"id\":\"l1\",\"creator\":\"zygo_a\",\"waiting_for\":\"nobody\"}]}");});rejects([&]{ow::parseWaiting("{\"waiting\":[]}");});
        {st::Policy stay,go;stay.settings={{"withdrawal","stay","stay","If you take back what you shared, it stays."}};go.settings={{"withdrawal","go","stay","If you take back what you built, it is removed for everyone."}};
         stay.preset=go.preset="public";
         ow::Player ann;ann.name="Ann";ann.shared=3;ann.waiting=1;ann.remnants=2;ann.imported=1;
         auto a=ow::removalText(stay,ann),b=ow::removalText(go,ann);
         require_exit_msg(a.find("7 objects")!=std::string::npos&&a.find("\"stay\"")!=std::string::npos&&a.find("remnant")!=std::string::npos&&a.find("nothing stays")!=std::string::npos,"removal under withdrawal stay: what stay means, and that nothing stays");
         require_exit_msg(b.find("\"go\"")!=std::string::npos&&b.find("removed for everyone")!=std::string::npos&&a!=b,"removal under withdrawal go");
         require_exit_msg(a.find("This is not a ban")!=std::string::npos&&b.find("This is not a ban")!=std::string::npos,"removal is not a ban, either way");
         auto rows=ow::rules(go);require_exit_msg(rows.size()==1&&rows[0]=="withdrawal = go (preset public: stay)   If you take back what you built, it is removed for everyone.","a rule's row: the value, the preset's where it differs, its words");}
    }
    {auto g=s;g.group=launcher::Group::Host;g.playerId=5;
     for(auto port:{0u,1023u,65436u,65535u}) {g.port=port;rejects([&]{launcher::config(g);});}   // 65436: the server's port (+ 100) would not exist
     // Any host port 1024..65435: the slot is the port's place in 49000..49014 (else 0); the server's port is the host's + 100.
     g.port=49000;require_exit_msg(mod::parseConfig(launcher::config(g)).slot==0&&launcher::worldPort(g)==49100,"the default port");
     g.port=49014;require_exit_msg(mod::parseConfig(launcher::config(g)).slot==14&&launcher::worldPort(g)==49114,"the last slot port");
     for(auto port:{1024u,49015u,50000u,65435u}){g.port=port;require_exit_msg(mod::parseConfig(launcher::config(g)).slot==0&&launcher::worldPort(g)==port+100,"a host port outside the slot range");}}
    for(auto name:{"\u0414\u043e\u0441\u0442\u0430\u0432\u0449\u0438\u043a","\u914d\u8fbe\u5458","Zo\u00eb"}){s.name=name;require_exit_msg(mod::parseConfig(launcher::config(s)).nickname==name,"a name in any language reaches the game");}
    for(auto name:{"", "x\"", "x\\", "x\n", "012345678901234567890123456789012", "a\u200bb", "\xff", "\u914d\u914d\u914d\u914d\u914d\u914d\u914d\u914d\u914d\u914d\u914d"}){s.name=name;rejects([&]{launcher::config(s);});}s.name="Porter";
    ci_invite v{};v.secret=s.secret;v.port=49000;v.n=2;v.route[0]={CI_LAN,{192,168,1,20}};v.route[1]={CI_VPN,{100,70,1,2}};
    char code[CI_CODE_MAX];require_exit_msg(ci_encode(&v,"DS",code,sizeof(code))>0,"DS code encoding");
    for(auto text:{std::string(code),std::string("openstrand://join/")+code,std::string("https://openstrand-mod.github.io/openstrand/join/#")+code,
                  std::string("deathstranding-coop://join/")+code,std::string("https://tommodotcommo.github.io/death-stranding-coop/join/#")+code}) {
        auto t=launcher::handlerCode(text);cr_result r{};auto kind=coop_recognise(t.data(),t.size(),"DS",&r);require_exit_msg((kind==CR_INVITE||kind==CR_LINK)&&r.invite.secret==v.secret&&r.invite.port==49000&&r.invite.n==2,"DS invite round trip");}
    ci_invite other{};require_exit_msg(ci_decode(code,strlen(code),"WIT",&other,nullptr)==CI_WRONG_GAME,"wrong game rejected");
    code[6]=code[6]=='1'?'2':'1';require_exit_msg(ci_decode(code,strlen(code),"DS",&other,nullptr)!=CI_OK,"damaged DS invite rejected");
    release_startup::Values values{{"COOP_MODULE_INSTANCE","C:\\Data"},{"COOP_REDIRECT_INSTANCE","C:\\Data\\redirect-data"},{"COOP_REDIRECT_STEAM","C:\\Steam"},
        {"COOP_REAL_LOCAL","C:\\Users\\P\\Local"},{"COOP_REAL_ROAMING","C:\\Users\\P\\Roaming"},{"COOP_REAL_DOCUMENTS","C:\\Users\\P\\Documents"},{"COOP_REAL_SAVEDGAMES","C:\\Users\\P\\Saved Games"},
        {"COOP_MODULE_POLICY","allowlist"},{"COOP_NETWORK_POLICY","enforce"},{"COOP_NETWORK_PEERS","100.90.1.2"}};
    auto t=release_startup::parse(launcher::ticket(values,"C:\\Game\\ds.exe",1000));
    require_exit_msg(release_startup::valid(t,L"c:\\game\\DS.exe",1000)&&!release_startup::valid(t,L"C:\\Other\\ds.exe",1000),"ticket bound to selected copy");
    require_exit_msg(!release_startup::valid(t,L"C:\\Game\\ds.exe",1200)&&!release_startup::valid(t,L"C:\\Game\\ds.exe",900),"ticket expiry and future bounds");
    using M=release_startup::Mode;require_exit_msg(release_startup::decide(true,false,false)==M::passthrough,"missing config must not close normally started game");
    require_exit_msg(release_startup::decide(false,false,false)==M::environment&&release_startup::decide(true,true,false)==M::environment,"lab remains fail closed");
    require_exit_msg(release_startup::decide(true,false,true)==M::ticket,"valid ticket enables isolation");
    {
        using namespace redirect;
        Policy p{L"c:\\users\\p\\local\\openstrand\\redirect-data",L"c:\\steam",{{L"c:\\users\\p\\local",L"c:\\users\\p\\local\\openstrand\\redirect-data\\local"}}};
        auto real=L"c:\\users\\p\\local\\kojimaproductions\\save";
        require_exit_msg(map(p,real,true).action==Action::deny,"lab still refuses nested real roots");
        require_exit_msg(map_query(p,real).action==Action::deny,"lab still refuses nested real-root queries");
        p.allowNestedInstance=true;
        auto r=map(p,real,true);
        require_exit_msg(r.action==Action::redirect&&r.path==p.instance+L"\\local\\kojimaproductions\\save","release LocalAppData save isolation");
        require_exit_msg(map(p,p.instance+L"\\local\\save",true).action==Action::allow,"release instance exclusion prevents recursion");
        require_exit_msg(map_query(p,real).action==Action::redirect,"release save attributes use isolated copy");
        auto files=map_query(p,L"c:\\users\\p\\local\\kojimaproductions\\*",true);
        require_exit_msg(files.action==Action::redirect&&files.path==p.instance+L"\\local\\kojimaproductions\\*","release enumeration uses isolated copy");
        require_exit_msg(map(p,L"c:\\users\\p\\elsewhere\\save",true).action==Action::deny,"release still refuses outside writes");
    }
    auto broken=t;broken["COOP_NETWORK_POLICY"]="log-only";require_exit_msg(!release_startup::valid(broken,L"C:\\Game\\ds.exe",1000),"network enforcement");
    broken=t;broken.erase("COOP_REAL_LOCAL");require_exit_msg(!release_startup::valid(broken,L"C:\\Game\\ds.exe",1000),"partial ticket rejected");
    {   // The game's own online service in co-op, a player's own choice: in the config of a group's game on Steam, with everything a launcher writes beside it; nowhere else.
        launcher::Session s;s.group=launcher::Group::Join;s.server="100.70.1.2";s.playerId=77;s.secret=5;s.name="Porter";s.noticeToken="Ab12cd34";s.sharedStory=true;s.serverWorld="a1b2c3d4";s.serverFreeBuild=true;
        require_exit_msg(!launcher::serviceOn(s)&&!mod::parseConfig(launcher::config(s)).gameService&&mod::parseConfig(launcher::config(s)).caseLedger,"off unless chosen");
        s.gameService=true;const auto c=mod::parseConfig(launcher::config(s));
        require_exit_msg(launcher::serviceOn(s)&&c.gameService&&!c.caseLedger&&!c.freeBuild&&c.serverWorld.empty()&&c.chat&&c.others&&c.buildReceived,"on: in the config, and what does not belong there is off");
        auto no=[&](auto change,const char* what){auto t=s;change(t);require_exit_msg(!launcher::serviceOn(t)&&launcher::config(t).find("game_service")==std::string::npos,what);};
        no([](auto& t){t.mainServer=true;},"not on the project's own server");no([](auto& t){t.openPlay=true;},"not where the server's jobs are for everyone");no([](auto& t){t.noSteam=true;},"on Steam only");
        no([](auto& t){t.serverTestMode=true;},"not with the server's test mode");
        {auto t=s;t.serverTestMode=true;require_exit_msg(launcher::serviceRefusal(t).find("test mode")!=std::string::npos,"and then no start at all: the save is kept for that service");
         t=s;t.noticeToken.clear();require_exit_msg(launcher::serviceRefusal(t).find("token")!=std::string::npos,"nor without a token");
         t=s;t.mainServer=true;require_exit_msg(launcher::serviceRefusal(s).empty()&&launcher::serviceRefusal(t).empty(),"nothing to say where it is on or has no place");
         t=s;t.gameService=false;t.noticeToken.clear();require_exit_msg(launcher::serviceRefusal(t).empty(),"nor where it was not asked for");}
        no([](auto& t){t.noticeToken.clear();},"not without the server's token");no([](auto& t){t.group=launcher::Group::None;},"not alone");
    }
    {   // The game's own online service in co-op: one more field, "1" or no ticket at all; the network stays enforced.
        const std::wstring game=L"C:\\Game\\ds.exe";auto with=values;with["COOP_GAME_SERVICE"]="1";
        const auto on=release_startup::parse(launcher::ticket(with,"C:\\Game\\ds.exe",1000));
        require_exit_msg(release_startup::valid(on,game,1000)&&on.size()==13&&!t.count("COOP_GAME_SERVICE"),"the service only where it was asked for");
        for(auto word:{"0","loopback","yes","11"}){auto other=on;other["COOP_GAME_SERVICE"]=word;require_exit_msg(!release_startup::valid(other,game,1000),"no other word opens it");}
        auto open=on;open["COOP_NETWORK_POLICY"]="log-only";require_exit_msg(!release_startup::valid(open,game,1000),"and never with the network open");
        auto less=on;less.erase("COOP_NETWORK_PEERS");require_exit_msg(!release_startup::valid(less,game,1000),"the field replaces no other");
    }
    rejects([&]{release_startup::parse("target=x\ntarget=y\n");});
    {   // The normal game with only the comfort switches: a ticket of its own. Neither kind is ever taken for the other.
        const auto normal=release_startup::parse(launcher::comfortTicket("C:\\Data","C:\\Game\\ds.exe",1000));const std::wstring game=L"C:\\Game\\ds.exe";
        require_exit_msg(release_startup::valid_comfort(normal,game,1000)&&normal.size()==4,"the normal game's ticket");
        require_exit_msg(!release_startup::valid(normal,game,1000)&&!release_startup::valid_comfort(t,game,1000),"no ticket is both kinds");
        require_exit_msg(!release_startup::valid_comfort(normal,L"C:\\Other\\ds.exe",1000)&&!release_startup::valid_comfort(normal,game,1200),"bound to its copy and its time");
        auto more=t;more["COOP_NETWORK_POLICY"]="game";require_exit_msg(!release_startup::valid(more,game,1000)&&!release_startup::valid_comfort(more,game,1000),"a co-op ticket with the game's network is no ticket");
        for(auto policy:{"enforce","log-only","Game"}){auto other=normal;other["COOP_NETWORK_POLICY"]=policy;require_exit_msg(!release_startup::valid_comfort(other,game,1000),"only the policy game");}
        for(auto name:{"KERNEL32.dll","msvcrt.dll","bcrypt.dll"})require_exit_msg(release_startup::comfort_import(name),"what comfort.dll imports");
        for(auto name:{"WS2_32.dll","winhttp.dll","wininet.dll","urlmon.dll","mod.dll","user32.dll",""})require_exit_msg(!release_startup::comfort_import(name),"and nothing that opens a connection");
        launcher::GroupChoices c;require_exit_msg(!launcher::comfortOf(c).any(),"nothing chosen, nothing on");
        c.skipKnownScenes=c.skipBtCamera=c.fewCargoLabels=true;auto on=mod::comfort::parse(mod::comfort::text(launcher::comfortOf(c)));
        require_exit_msg(on.btCamera&&!on.results&&!on.loadingWait&&on.scenes==mod::flow::Scenes::Repeated&&on.labels==mod::cargolabels::Show::Few,"the same switches as under Group settings");
        c.skipAllScenes=c.noCargoLabels=c.skipResults=c.hideTips=c.skipLoadingWait=true;on=mod::comfort::parse(mod::comfort::text(launcher::comfortOf(c)));
        require_exit_msg(on.results&&on.tips&&on.loadingWait&&on.scenes==mod::flow::Scenes::All&&on.labels==mod::cargolabels::Show::None,"the wider of two wins");
        // Whatever else is chosen, nothing of it reaches the file.
        for(auto& e:launcher::extras())c.*e.field=true;
        c.spectate=c.storyBosses=c.fights=true;require_exit_msg(mod::comfort::text(launcher::comfortOf(c))=="{\"skip_bt_camera\":true,\"hide_tips\":true,\"skip_results\":true,\"skip_loading_wait\":true,\"skip_scenes\":\"all\",\"cargo_labels\":\"none\"}\n","no co-op choice is in it");
    }
    {   // A player named José with the game in D:\Spiele\Ä: the ticket carries the folders as UTF-8 and reads back the same.
        const std::string jose="C:\\Users\\Jos\xc3\xa9 M\xc3\xbcller\\AppData",game="D:\\Spiele\\\xc3\x84\\\xe6\x9d\x8e \xce\xa9\\ds.exe";
        release_startup::Values u{{"COOP_MODULE_INSTANCE",jose+"\\Local\\OpenStrand"},{"COOP_REDIRECT_INSTANCE",jose+"\\Local\\OpenStrand\\redirect-data"},{"COOP_REDIRECT_STEAM","D:\\Spiele\\\xc3\x84"},
            {"COOP_REAL_LOCAL",jose+"\\Local"},{"COOP_REAL_ROAMING",jose+"\\Roaming"},{"COOP_REAL_DOCUMENTS","C:\\Users\\Jos\xc3\xa9 M\xc3\xbcller\\Documents"},{"COOP_REAL_SAVEDGAMES","C:\\Users\\Jos\xc3\xa9 M\xc3\xbcller\\Saved Games"},
            {"COOP_MODULE_POLICY","allowlist"},{"COOP_NETWORK_POLICY","enforce"},{"COOP_NETWORK_PEERS","127.0.0.1"}};
        std::string text;release_startup::Values back;
        try{text=launcher::ticket(u,game,1000);back=release_startup::parse(text);}catch(const std::exception&){require_exit_msg(false,"a Unicode ticket is accepted");}
        require_exit_msg(text.find("D:\\Spiele\\\xc3\x84\\")!=std::string::npos&&back.count("COOP_REAL_LOCAL")&&back.at("COOP_REAL_LOCAL")==jose+"\\Local","a Unicode ticket is written as UTF-8 and reads back");
        require_exit_msg(release_startup::valid(back,L"d:\\SPIELE\\\u00e4\\\u674e \u03c9\\DS.EXE",1000)&&!release_startup::valid(back,L"D:\\Spiele\\A\\\u674e \u03a9\\ds.exe",1000),"bound to their game folder, in any case");
        rejects([&]{launcher::ticket(u,"D:\\Spiele\\\xc4\\ds.exe",1000);});   // an ANSI byte is not a path
        // launcher.ini keeps the game folder in UTF-8; the launcher reads it back with iniGet, not in the ANSI code page.
        auto ini=launcher::settingsText("[launcher]\nname=Porter\n",{{"game","D:\\Spiele\\\xc3\x84\\DEATH STRANDING"}});
        require_exit_msg(launcher::strand::iniGet(ini,"launcher","game")=="D:\\Spiele\\\xc3\x84\\DEATH STRANDING","a Unicode game folder round-trips through launcher.ini");
    }
    {   // launcher.ini read for a change: missing is "", present is its text, unreadable throws (never "": the write would drop every saved server)
        const auto ini=root/"settings-read"/"launcher.ini";fs::create_directories(ini.parent_path());
        require_exit_msg(launcher::readSettingsFile(ini).empty(),"a settings file never made reads as empty");
        {std::ofstream(ini,std::ios::binary)<<"[launcher]\nname=Porter\n[server-a1b2c3d4e5f6a7b8]\noffer_builds=no\n";}
        require_exit_msg(launcher::readSettingsFile(ini).find("[server-a1b2c3d4e5f6a7b8]")!=std::string::npos,"a settings file reads back whole");
        std::error_code ec;fs::permissions(ini,fs::perms::none,ec);
        if(!std::ifstream(ini)){   // not as root: the file is really unreadable
            bool threw=false;try{launcher::readSettingsFile(ini);}catch(const std::exception&){threw=true;}require_exit_msg(threw,"an unreadable settings file is an error, not an empty one");
        }
        fs::permissions(ini,fs::perms::owner_read|fs::perms::owner_write,ec);
    }
    fs::create_directories(root/"redirect-data/local/Game");std::ofstream(root/"redirect-data/local/Game/save")<<"fake isolated save";
    fs::create_directories(root/"real");std::ofstream(root/"real/save")<<"untouched sentinel";
    launcher::backup(root,root/"backup1");require_exit_msg(fs::exists(root/"backup1/local/Game/save")&&!fs::exists(root/"backup1/mod"),"backup only isolated save trees");
    fs::create_symlink(root/"real/save",root/"redirect-data/local/leak");rejects([&]{launcher::backup(root,root/"backup2");});
    fs::remove(root/"redirect-data/local/leak");fs::create_hard_link(root/"real/save",root/"redirect-data/local/hardlink");rejects([&]{launcher::backup(root,root/"backup3");});
    fs::remove(root/"redirect-data/local/hardlink");
    require_exit_msg(fs::file_size(root/"real/save")==18,"real save sentinel unchanged");
    require_exit_msg(launcher::backupAllowed(false)&&!launcher::backupAllowed(true),"backup requires a closed game");
    fs::create_directory_symlink(root/"real",root/"linked");rejects([&]{launcher::atomicWrite(root/"linked/child/out","x");});require_exit_msg(!fs::exists(root/"real/child"),"no write through linked ancestor");
    {   // A full disk or a locked file never costs the settings file: the old text stays whole (the copy this replaced
        // wrote straight into the .tmp, never checked the close and never flushed to the disk).
        auto file=root/"settings-keep"/"launcher.ini";launcher::atomicWrite(file,"[launcher]\nname=Old\n");
        common::fileFaults().writeAfter=4;rejects([&]{launcher::atomicWrite(file,"[launcher]\nname=New and longer\n");});common::fileFaults()={};
        require_exit_msg(launcher::readSettingsFile(file)=="[launcher]\nname=Old\n"&&!fs::exists(root/"settings-keep"/"launcher.ini.tmp"),"a full disk leaves the old settings file whole and no .tmp");
        common::fileFaults().move=true;rejects([&]{launcher::atomicWrite(file,"[launcher]\nname=New\n");});common::fileFaults()={};
        require_exit_msg(launcher::readSettingsFile(file)=="[launcher]\nname=Old\n","a move that fails leaves the old settings file whole");
        launcher::atomicWrite(file,"[launcher]\nname=New\n");require_exit_msg(launcher::readSettingsFile(file)=="[launcher]\nname=New\n","an ordinary write replaces it");
        // A file another program holds for a moment (the virus scanner, a game that has just read it): the write waits and goes through.
        common::fileFaults().moveBlocked=2;launcher::atomicWrite(file,"[launcher]\nname=Waited\n");common::fileFaults()={};
        require_exit_msg(launcher::readSettingsFile(file)=="[launcher]\nname=Waited\n","a briefly held file is replaced after a wait");
        // Held for good: the write fails, naming the file and the system error, and the old text stays.
        common::fileFaults().moveBlocked=1000;std::string held;
        try{launcher::atomicWrite(file,"[launcher]\nname=Other\n");}catch(const std::exception& e){held=e.what();}
        common::fileFaults()={};
        require_exit_msg(held.find("launcher.ini")!=std::string::npos&&held.find("32")!=std::string::npos&&launcher::readSettingsFile(file)=="[launcher]\nname=Waited\n"&&!fs::exists(root/"settings-keep"/"launcher.ini.tmp"),"a file held for good fails with its name and the system error, the old text whole");
        // Held for good, but already holding exactly these bytes (the same session written again): nothing is lost, no error.
        common::fileFaults().moveBlocked=1000;launcher::atomicWrite(file,"[launcher]\nname=Waited\n");common::fileFaults()={};
        require_exit_msg(launcher::readSettingsFile(file)=="[launcher]\nname=Waited\n"&&!fs::exists(root/"settings-keep"/"launcher.ini.tmp"),"a held file that already has these bytes is not an error");
        // The target missing: created.
        auto fresh=root/"settings-keep"/"fresh.ini";launcher::atomicWrite(fresh,"[launcher]\nname=Fresh\n");require_exit_msg(launcher::readSettingsFile(fresh)=="[launcher]\nname=Fresh\n","a missing target is created");
    }
    {   // Diagnostics report: what a bug report needs, without the session secret, invites, other people's addresses
        // or the Windows user name; the newest logs only, their ends only; bounded.
        const auto npos=std::string::npos;fs::path d=root/"diag";fs::create_directories(d/"redirect-data/mod");
        {std::ofstream f(d/"redirect-data/mod/mod.json");f<<"{\"role\":\"host\",\"peer\":\"203.0.113.7\",\"session\":305419896,\"nickname\":\"Porter\"}";}
        {std::ofstream f(d/"redirect-data/mod/mod-1-a.log");f<<"old log\n";}
        {std::ofstream f(d/"redirect-data/mod/mod-2-b.log");
         for(int i=0;i<400;++i)f<<"line "<<i<<" peer 203.0.113.7:49001 session=305419896 at C:\\Users\\Ana Smith\\AppData\\Local\\X\n";
         f<<"HANDSHAKE ok 127.0.0.1 version 1.2.3.4.5\n";}
        fs::last_write_time(d/"redirect-data/mod/mod-1-a.log",fs::last_write_time(d/"redirect-data/mod/mod-2-b.log")-std::chrono::hours(1));
        {std::ofstream f(d/"redirect-data/redirect-9-c.log",std::ios::binary);std::string s="READY\tinvite DS-ABCD1234EFGH5678 from /Users/ana/x\r\n";
         f.put(char(0xff));f.put(char(0xfe));for(char c:s){f.put(c);f.put(0);}}
        auto r=launcher::diagnostics(d,"launcher 0.1.0 test\ngame folder ok");
        require_exit_msg(r.find("launcher 0.1.0 test")!=npos&&r.find("\"role\":\"host\"")!=npos&&r.find("mod-2-b.log")!=npos&&r.find("line 399 ")!=npos
              &&r.find("READY")!=npos&&r.find("crash record ==\n(none)")!=npos&&r.find("redirect-data/mod/mod.json")!=npos,"diagnostics content");
        require_exit_msg(r.find("old log")==npos&&r.find("line 50 ")==npos&&r.find("line 101 ")!=npos,"newest log, last lines only");
        require_exit_msg(r.find("305419896")==npos&&r.find("ABCD1234")==npos&&r.find("\"session\":<hidden>")!=npos&&r.find("DS-<hidden>")!=npos,"session secret and invite hidden");
        require_exit_msg(r.find("203.0.113.7")==npos&&r.find("203.0.x.x:49001")!=npos&&r.find("127.0.0.1")!=npos&&r.find("1.2.3.4.5")!=npos,"other addresses shortened; loopback and version numbers kept");
        require_exit_msg(r.find("Ana Smith")==npos&&r.find("Users\\<user>\\AppData")!=npos&&r.find("/Users/<user>/x")!=npos,"Windows user name hidden");
        require_exit_msg(launcher::redact("Local\\KojimaProductions\\DeathStrandingDC\\239700001\\profile account 239700002 steam_76561198000000001 76561198000000002 userdata/239700003/1850570")
              =="Local\\KojimaProductions\\DeathStrandingDC\\<steam-account>\\profile account <steam-account> steam_<steam-account> <steam-id> userdata/<steam-account>/1850570","Steam accounts are hidden in the text report");
        require_exit_msg(launcher::redact("LocalLow\\KojimaProductions\\DeathStrandingDC\\0123456789abcdef0123456789ABCDEF\\profile epic_0123456789abcdef0123456789abcdef x_0123456789abcdef0123456789abcdef")
              =="LocalLow\\KojimaProductions\\DeathStrandingDC\\<epic-account>\\profile epic_<epic-account> x_0123456789abcdef0123456789abcdef","Epic accounts are hidden in the text report");
        require_exit_msg(launcher::redact("systemappdata\\xgs\\000900000123ABCD_00000000000000000000000012abcdef\\profile ms_0123456789abcdef0123456789abcdef xgs\\000900000123abcd_12")
              =="systemappdata\\xgs\\<xbox-account>\\profile ms_<xbox-account> xgs\\000900000123abcd_12","Xbox accounts are hidden in the text report");
        require_exit_msg(launcher::redact("sessions 12 DS-AB 10.1.2.3 300.1.2.3 x\\users\\")=="sessions 12 DS-AB 10.1.x.x 300.1.2.3 x\\users\\","only real secrets, addresses and names change");
        auto big=launcher::diagnostics(d,std::string(400000,'h'));
        require_exit_msg(big.size()<=launcher::DiagnosticsMax&&big.find("(report shortened)")!=npos&&r.size()<launcher::DiagnosticsMax,"report bounded");
        {   // what the exporter left behind: its own words reach the player, never a guess
            auto ok=launcher::diagnosticsResult(0,"\xef\xbb\xbfOK C:\\Users\\p\\Desktop\\a.zip\r\nNOTE not saved in X\r\n","");
            require_exit_msg(ok.ok&&ok.zip=="C:\\Users\\p\\Desktop\\a.zip"&&ok.notes.size()==1&&ok.notes[0]=="not saved in X","a saved zip, with its notes");
            require_exit_msg(launcher::diagnosticsResult(1,"OK C:\\a.zip","").ok,"a saved zip counts whatever the exit code");
            auto err=launcher::diagnosticsResult(1,"ERR save the zip: no folder took the zip.\nNOTE at line 3","x");
            require_exit_msg(!err.ok&&err.reason=="save the zip: no folder took the zip."&&err.notes.size()==2&&err.notes[1]=="output: x","the exporter's reason");
            auto none=launcher::diagnosticsResult(5,"","\r\nThis script is blocked by policy.\r\nmore\r\n");
            require_exit_msg(!none.ok&&none.reason.find("code 5")!=npos&&none.reason.find("blocked by policy")!=npos,"a script that never ran: PowerShell's words");
            require_exit_msg(!launcher::diagnosticsResult(0,"OK ","").ok&&!launcher::diagnosticsResult(0,"","").ok,"no zip is not a success");
        }
        require_exit_msg(launcher::diagnostics(root/"no-such-folder","h").find("(missing)")!=npos,"a missing data folder still gives a report");
    }
    // Collections (../docs/COLLECTIONS.md): a pasted text and a .dsk file read and checked, the file's name, its round trip.
    {
        namespace st=launcher::strand;
        collection::Collection c;c.name="Lake camp";c.items.resize(2);c.items[1].type='e';c.items[1].dx=1200;std::string why,good=collection::write(c,why);
        require_exit_msg(!good.empty(),"a collection for the launcher's tests");
        std::string text,description;
        require_exit_msg(st::readCollection("Here: "+good+" (from Ann)",text,description,why)&&text==good&&description=="2 structures (1 cairn, 1 ladder), named Lake camp","a pasted collection is found and described");
        std::string wrapped;for(size_t i=0;i<good.size();++i){wrapped+=good[i];if(i%30==29)wrapped+="\r\n";}
        require_exit_msg(st::readCollection(wrapped,text,description,why)&&text.find('\n')==std::string::npos,"a wrapped paste is joined");
        require_exit_msg(!st::readCollection("no collection here",text,description,why)&&why.find("DSK1-")!=std::string::npos,"a text without one");
        std::string changed=good;changed[7]=changed[7]=='A'?'B':'A';
        require_exit_msg(!st::readCollection(changed,text,description,why)&&why.find("cannot be read")!=std::string::npos,"a changed collection is refused before it is sent");
        require_exit_msg(!st::readCollection(std::string(70000,'x'),text,description,why),"too long a paste");
        require_exit_msg(st::collectionFileName("Lake camp!",1795000000)=="Lake-camp-20261118-110640.dsk"&&st::collectionFileName("",0)=="collection-19700101-000000.dsk"
              &&st::collectionFileName("../../x",0)=="x-19700101-000000.dsk","the file's name is safe");
        auto folder=fs::temp_directory_path()/("ds-collections-"+std::to_string(std::time(nullptr))+"-"+std::to_string(std::rand()));
        auto file=st::saveCollection(folder/"collections",good,"Lake camp",1795000000,why);
        require_exit_msg(!file.empty()&&fs::path(file).filename()=="Lake-camp-20261118-110640.dsk","saved in the collections folder");
        auto second=st::saveCollection(folder/"collections",good,"Lake camp",1795000000,why);
        require_exit_msg(!second.empty()&&second!=file&&fs::exists(file),"a second save never overwrites the first");
        require_exit_msg(st::loadCollection(file,text,description,why)&&text==good,"loaded back");
        {common::fileFaults().writeAfter=10;auto cut=st::saveCollection(folder/"collections",good,"Full disk",1795000100,why);common::fileFaults()={};
         size_t files=0;for(auto& e:fs::directory_iterator(folder/"collections"))if(e.path().filename().string().find("Full-disk")==0)++files;
         require_exit_msg(cut.empty()&&files==0&&why.find("Cannot write")==0,"a full disk saves no cut collection file and leaves no .tmp");}
        require_exit_msg(st::saveCollection(folder/"collections",changed,"x",0,why).empty(),"a bad collection is not saved");
        {std::ofstream(folder/"big.dsk",std::ios::binary)<<std::string(70000,'0');}
        require_exit_msg(!st::loadCollection(folder/"big.dsk",text,description,why)&&!st::loadCollection(folder/"none.dsk",text,description,why),"too big a file, and none");
        std::error_code e;fs::remove_all(folder,e);
    }
    {   // Cargo hand-over and the group features that had an umbrella (new_group_features, dissolved 2026-12-04): real mod parser, host
        // and join, keyed and older servers. Hand-over is on with the token and other players drawn; the six others follow their own choices.
        using GroupChoices_=launcher::GroupChoices;
        struct Feature {const char* key;bool mod::Config::*field;bool token;bool bodies;bool GroupChoices_::*choice;};
        const Feature features[]={
            {"lost_cargo_notices",&mod::Config::lostCargoNotices,true,false,&GroupChoices_::lostCargoNotices},
            {"group_materials",&mod::Config::groupMaterials,true,false,&GroupChoices_::groupMaterials},
            {"group_signs",&mod::Config::groupSigns,true,false,&GroupChoices_::groupSigns},
            {"story_panel",&mod::Config::storyPanel,false,false,&GroupChoices_::storyPanel},
            {"group_rescue",&mod::Config::groupRescue,false,true,&GroupChoices_::groupRescue},
            {"group_signals",&mod::Config::groupSignals,false,true,&GroupChoices_::groupSignals},
            {"group_shout",&mod::Config::groupShout,false,true,&GroupChoices_::groupShout}};
        require_exit_msg(launcher::GroupChoices{}.groupSignals&&launcher::GroupChoices{}.groupShout&&launcher::GroupChoices{}.groupRescue&&launcher::GroupChoices{}.lostCargoNotices&&launcher::GroupChoices{}.groupMaterials&&launcher::GroupChoices{}.groupSigns&&launcher::GroupChoices{}.groupLoad,"materials, signs, loading, signals, shouts, rescue and lost-cargo notices are on by default");
        for(auto group:{launcher::Group::Host,launcher::Group::Join})
        for(bool all:{false,true})for(bool token:{false,true})for(bool keyed:{false,true})
        for(unsigned bodies:{1u,15u,32u,40u}){
            launcher::Session one;one.group=group;one.server="100.70.1.2";one.playerId=77;
            one.noticeToken=token?"Ab12cd34":"";one.othersDrawn=bodies;
            for(const auto& feature:features)one.choices.*(feature.choice)=all;
            if(keyed){one.signInTicket="abc123";one.relayToken="tok9";}
            auto text=launcher::config(one);auto parsed=mod::parseConfig(text);
            for(const auto& feature:features){
                const bool expected=all&&(!feature.token||token);
                require_exit_msg(parsed.*(feature.field)==expected,feature.key);
                require_exit_msg((text.find(std::string("\"")+feature.key+"\":")!=std::string::npos)==expected,feature.key);
            }
            require_exit_msg(parsed.groupHandover==token&&(text.find("\"group_handover\":")!=std::string::npos)==token,"hand-over needs the notice token and no setting");
            require_exit_msg(parsed.groupLoad==token&&(text.find("\"group_load\":")!=std::string::npos)==token,"loading is on by default with the token");
            const bool handover=token;
            require_exit_msg((text.find("\"handover_key\":72")!=std::string::npos)==handover,"handover_key explicitly written only with handover");
            if(handover)require_exit_msg(parsed.handoverKey==0x48&&parsed.handoverKey!=parsed.passengerKey
                              &&parsed.handoverKey!=parsed.routeRecordKey,"handover_key is H and distinct from other keys");
            require_exit_msg(parsed.strandToken==(token?"Ab12cd34":""),"the group features reuse the available notice token");
        }
        {   launcher::Session one;
            auto before=launcher::config(one);one.choices.groupSignals=one.choices.groupRescue=true;
            require_exit_msg(launcher::config(one)==before,"the group features leave a solo config unchanged");
        }
        // Zero bodies is already refused by the group's relay config. The fragment must add no body interactions.
        launcher::Session zero;zero.group=launcher::Group::Host;zero.playerId=77;
        zero.othersDrawn=0;zero.noticeToken="Ab12cd34";auto fragment=launcher::groupFeaturesConfig(zero);
        require_exit_msg(fragment.empty(),"no hand-over without bodies");
        rejects([&]{launcher::config(zero);});   // fail before writing a config the game would refuse
    }
    {   // The Group settings page (group_features.h): defaults change nothing, each choice reaches the mod's real parser, a
        // choice that needs the notice token is left out without it, and the ini keeps what the player chose.
        launcher::GroupChoices none;none.spectate=none.storyBosses=none.fights=false;for(auto& e:launcher::extras())none.*e.field=false;   // every choice off
        require_exit_msg(none.storyFinish=="each"&&!none.spectate&&!none.storyBosses&&!none.fights&&none.enemyAuthority
              &&none.bodyDetail==30&&none.bodyHide==0&&none.cutsceneSkip=="each"&&none.cutsceneVote==60&&true,"the Group settings start off, at the mod's defaults");
        auto base=[&](launcher::Group group,bool token){launcher::Session s;s.group=group;s.server="100.70.1.2";s.playerId=77;s.noticeToken=token?"Ab12cd34":"";return s;};
        for(auto group:{launcher::Group::Host,launcher::Group::Join})for(bool token:{false,true}){
            auto s=base(group,token);s.choices=none;auto before=launcher::config(s);
            {auto d=base(group,token);   // split story cargo is always on in group play: nothing is ever written as false
             require_exit_msg(launcher::groupChoicesConfig(d).find("\"share_story_cases\":false")==std::string::npos&&mod::parseConfig(launcher::config(d)).shareStoryCases==token,"split story cargo is on with the token, whatever the choices");}
            require_exit_msg(launcher::config(s)==before&&launcher::groupChoicesConfig(s)==std::string(token?",\"share_story_cases\":true,\"story_dialogs\":true,\"story_finish\":\"each\",\"story_lead\":\"each\",\"story_early_finish\":\"allow\"":"")+",\"group_bosses\":false"+(token?",\"group_enemy_authority\":true,\"group_gazer_authority\":true,\"group_bt_hunts\":true,\"group_enemy_restrain\":true,\"group_enemy_perceive_apply\":true,\"group_enemy_perceive_pick_apply\":true":"")+",\"host_fights\":false,\"join_fights\":false","with every choice off the config has the story cargo and the MULEs that react to every Sam, with the token, and the bosses and fights written as off");
            require_exit_msg(mod::parseConfig(before).groupEnemyAuthority==token&&mod::parseConfig(before).groupGazerAuthority==token&&mod::parseConfig(before).groupBtHunts==token,"on by default where the mod takes it, and with it the BTs");require_exit_msg(mod::parseConfig(before).shareStoryCases==token&&mod::parseConfig(before).groupOrders==token&&mod::parseConfig(before).caseLedger==token,"split story cargo is written with the token; the case ledger is on with the token");
            {   // the parts that change the game, each proven live, are on for players: read back by the mod's own parser
                auto d=base(group,token);auto g=mod::parseConfig(launcher::config(d));
                require_exit_msg(g.othersGearLooksApply&&g.othersHeldApply&&g.othersSoundApply&&g.othersVoiceApply&&g.throwSend&&g.throwPropsApply,"gear looks, held props, steps, voice and thrown grenades show on the other players' bodies");
                require_exit_msg(g.orderGateApply==token&&g.orderHideApply==token&&g.storyLead=="each","the order gate is ready with the token but leads nobody until the player or the host chooses, and the order list follows the group");
                require_exit_msg(g.groupEnemyRestrain==token&&g.groupEnemyPerceiveApply==token&&g.groupEnemyPerceivePickApply==token,"tie-ups count and enemies notice everyone, where the MULEs react to every Sam");
                require_exit_msg(g.vehicleDriveApply==token&&g.parkedVehicles==token,"the others' vehicles are real ones, with the parked vehicles");
                require_exit_msg(g.storyFactsApply==g.storyFacts&&g.subtitleRelayApply==g.subtitleRelay&&(!token||(g.storyFactsApply&&g.subtitleRelayApply)),"the group's story facts are set and its subtitles shown, with the mirror and the relay (proven live 2026-12-16)");
                require_exit_msg(!g.titleFlow&&!g.titleFlowApply,"a group that is not one shared story gets no title flow (the mod turns it on with story_shared only)");
                require_exit_msg(g.groupEnemyNativeDamage==token&&g.groupCorpseApply&&g.groupBaggageGateApply&&g.warShells,
                                 "the MULEs' native hit path (with their authority), the corpse hide, the baggage gate and the war shells, proven live 2026-12-16, are on by the mod's defaults");
                d.choices.enemyAuthority=false;d.choices.parkedVehicles=false;g=mod::parseConfig(launcher::config(d));
                require_exit_msg(!g.groupGazerAuthority&&!g.groupBtHunts&&!g.groupEnemyRestrain&&!g.groupEnemyPerceiveApply&&!g.groupEnemyPerceivePickApply&&!g.vehicleDriveApply&&!g.groupEnemyNativeDamage,"off with the choice they belong to");
            }
            s.choices.enemyAuthority=false;require_exit_msg(!mod::parseConfig(launcher::config(s)).groupEnemyAuthority&&launcher::groupChoicesConfig(s).find("group_enemy_authority")==std::string::npos,"off when the player turned it off");s.choices=none;
            {auto alone=s;alone.othersDrawn=0;require_exit_msg(launcher::groupChoicesConfig(alone).find("group_enemy_authority")==std::string::npos,"not written with no other players drawn");}
            auto text=launcher::config(s);auto parsed=mod::parseConfig(text);
            require_exit_msg(parsed.shareStoryCases==token&&parsed.groupOrders==token,"split story cargo needs the notice token (it is written with the orders)");
            require_exit_msg((text.find("\"share_story_cases\":true")!=std::string::npos)==token,"split story cargo written only with the token");
            require_exit_msg(text.find("story_take_cases")==std::string::npos&&text.find("story_last_case")==std::string::npos&&text.find("story_delivered_cargo")==std::string::npos,"the retired story keys are never written (the case ledger keeps one object per case)");
            s.choices.storyFinish="host";parsed=mod::parseConfig(launcher::config(s));require_exit_msg(parsed.storyFinish==(token?"host":"each"),"host finish reaches the mod only with the token");
            s.choices.storyFinish="together";
            parsed=mod::parseConfig(launcher::config(s));
            require_exit_msg(!token||parsed.storyFinish=="together","the story choices reach the mod");
            s.choices=none;s.choices.storyFinish="together";
            require_exit_msg(mod::parseConfig(launcher::config(s)).storyFinish==(token?"together":"each"),"the story choices follow split story cargo, which is always on");
            s.choices=none;s.choices.spectate=s.choices.storyBosses=s.choices.fights=true;
            {bool refused=false;try{parsed=mod::parseConfig(launcher::config(s));}catch(const std::exception&){refused=true;}
             require_exit_msg(!refused,"a choice never makes a config the mod refuses");}
            require_exit_msg(parsed.spectate&&parsed.groupBosses&&parsed.hostFights&&parsed.joinFights,"the experimental group choices reach the mod");
            require_exit_msg(parsed.groupBossHiggs&&parsed.groupBossCliff,"story bosses together covers the human bosses");
            {   // the mod defaults the shared bosses and fights on, so a choice that is off is written as false and a choice that is on reaches it
                auto off=base(group,token);off.choices=none;off.othersDrawn=1;auto po=mod::parseConfig(launcher::config(off));
                require_exit_msg(!po.groupBosses&&!po.groupBossHiggs&&!po.groupBossCliff&&!po.hostFights&&!po.joinFights,"shared bosses and fights turned off reach the mod as off");
                auto lone=off;lone.othersDrawn=0;lone.choices.storyBosses=false;
                require_exit_msg(launcher::groupChoicesConfig(lone).find("\"group_bosses\":false")!=std::string::npos,"story bosses turned off are written whatever the players drawn");
                auto on=off;on.choices.storyBosses=on.choices.fights=true;auto pn=mod::parseConfig(launcher::config(on));
                require_exit_msg(pn.groupBosses&&pn.groupBossHiggs&&pn.groupBossCliff&&pn.hostFights&&pn.joinFights,"shared bosses and fights turned on reach the mod as on");
                auto half=off;half.choices.fights=true;auto ph=mod::parseConfig(launcher::config(half));
                require_exit_msg(ph.hostFights&&ph.joinFights&&!ph.groupBosses,"the fights box writes both mod keys with its one value, and is not the story bosses");
                auto offText=launcher::groupChoicesConfig(off);
                require_exit_msg(offText.find("\"host_fights\":false")!=std::string::npos&&offText.find("\"join_fights\":false")!=std::string::npos,"the fights box unticked writes both mod keys as false");
                auto onText=launcher::groupChoicesConfig(half);
                require_exit_msg(onText.find("\"host_fights\":true")!=std::string::npos&&onText.find("\"join_fights\":true")!=std::string::npos,"the fights box ticked writes both mod keys as true");
                require_exit_msg(launcher::groupChoicesFromIni("[launcher]\nhost_fights=0\njoin_fights=0\n").fights&&!launcher::groupChoicesFromIni("[launcher]\ngroup_fights=0\n").fights,"the box reads its own key; an old file's host_fights and join_fights lines are ignored");
                std::string fp;for(auto& kv:launcher::groupChoicesPairs(half.choices))fp+=kv.first+";";
                require_exit_msg(fp.find("group_fights;")!=std::string::npos&&fp.find("host_fights")==std::string::npos&&fp.find("join_fights")==std::string::npos,"the launcher.ini has one key for the fights, and the two of the mod are never saved there");
            }
            require_exit_msg(parsed.retiredKeys.empty()&&launcher::config(s).find("group_enemy_positions")==std::string::npos,"the retired MULEs in the same place is never written");
            s.choices=none;s.choices.bodyDetail=60;s.choices.bodyHide=400;
            parsed=mod::parseConfig(launcher::config(s));
            require_exit_msg(parsed.bodyDetailMetres==60&&parsed.bodyHideMetres==400,"the far-character distances reach the mod");
            s.choices.bodyDetail=30;s.choices.bodyHide=0;
            require_exit_msg(launcher::config(s)==before,"distances at the mod's defaults are not written");
            s.choices.bodyDetail=launcher::BodyMetresMax+1;
            require_exit_msg(launcher::config(s)==before,"a distance the mod would refuse is not written");
            s.choices=none;s.choices.cutsceneSkip="majority";s.choices.cutsceneVote=30;
            {auto text=launcher::config(s);parsed=mod::parseConfig(text);
             require_exit_msg(token?(parsed.cutsceneSkip=="majority"&&parsed.cutsceneVoteSeconds==30&&!parsed.cutsceneTogether):text==before,"the cutscene choices reach the mod, with the token only");}
            for(auto rule:{"all","host","each"}){s.choices=none;s.choices.cutsceneSkip=rule;parsed=mod::parseConfig(launcher::config(s));require_exit_msg(parsed.cutsceneSkip==(token?rule:"each"),"every cutscene rule is written");}
            s.choices=none;s.choices.cutsceneSkip="each";s.choices.cutsceneVote=60;require_exit_msg(launcher::config(s)==before,"cutscene choices at the mod's defaults are not written");
            s.choices.cutsceneSkip="players";s.choices.cutsceneVote=9;require_exit_msg(launcher::config(s)==before,"a rule or a limit the mod would refuse is not written");
            s.choices.cutsceneVote=121;require_exit_msg(launcher::config(s)==before,"a limit above 120 s is not written");
            // Watching a friend's cutscene: automatic is near in a shared story (the mod's default, not written) and off in each one's own; an explicit choice wins; the numbers when not at the defaults; with the token only
            s.choices=none;parsed=mod::parseConfig(launcher::config(s));require_exit_msg(parsed.cutsceneWatch=="near"&&launcher::config(s)==before,"watching is near by default");
            {auto own=s;own.ownStory=true;parsed=mod::parseConfig(launcher::config(own));require_exit_msg(parsed.cutsceneWatch==(token?"off":"near"),"automatic watching is off in a story of one's own, with the token");
             own.choices.cutsceneWatch="near";parsed=mod::parseConfig(launcher::config(own));require_exit_msg(parsed.cutsceneWatch=="near","an explicit near wins over one's own story");
             own.choices.cutsceneWatch="anywhere";parsed=mod::parseConfig(launcher::config(own));require_exit_msg(parsed.cutsceneWatch==(token?"anywhere":"near"),"an explicit anywhere wins over one's own story");}
            for(auto w:{"off","anywhere"}){s.choices=none;s.choices.cutsceneWatch=w;parsed=mod::parseConfig(launcher::config(s));require_exit_msg(parsed.cutsceneWatch==(token?w:"near"),"every watching choice is written");}
            s.choices=none;s.choices.cutsceneWatchMetres=0;s.choices.cutsceneShortSeconds=0;parsed=mod::parseConfig(launcher::config(s));
            require_exit_msg(parsed.cutsceneWatchMetres==(token?0u:120u)&&parsed.cutsceneShortSeconds==(token?0u:15u),"the distance and the shortest length are written when they are not the defaults");
            s.choices.cutsceneWatchMetres=100001;s.choices.cutsceneShortSeconds=601;require_exit_msg(launcher::config(s)==before,"a distance or a length the mod would refuse is not written");s.choices=none;
        }
        {launcher::Session solo;solo.choices.spectate=solo.choices.fights=true;solo.choices.bodyDetail=90;
         launcher::Session plain;
         require_exit_msg(launcher::config(solo)==launcher::config(plain),"group choices leave a solo config unchanged");}
        launcher::GroupChoices set;set.spectate=set.storyBosses=set.fights=true;set.storyFinish="together";set.bodyDetail=75;set.bodyHide=900;set.cutsceneSkip="host";set.cutsceneVote=45;
        std::string ini;for(auto& kv:launcher::groupChoicesPairs(set))ini=launcher::strand::iniSet(ini,"launcher",kv.first,kv.second);
        auto back=launcher::groupChoicesFromIni(ini);
        require_exit_msg(back.storyFinish=="together"&&back.spectate&&back.storyBosses&&back.fights&&back.bodyDetail==75&&back.bodyHide==900&&back.cutsceneSkip=="host"&&back.cutsceneVote==45,"the choices are kept in the settings and read back");
        for(std::string mode:{"each","one"}){launcher::Session s2;s2.group=launcher::Group::Host;s2.server="100.70.1.2";s2.playerId=77;s2.noticeToken="token";s2.choices.storyLead=mode;
         require_exit_msg(launcher::groupChoicesConfig(s2).find("\"story_lead\":\""+mode+"\"")!=std::string::npos&&mod::parseConfig(launcher::config(s2)).storyLead==mode,"the story lead choice reaches the mod");
         std::string kept;for(auto& kv:launcher::groupChoicesPairs(s2.choices))kept=launcher::strand::iniSet(kept,"launcher",kv.first,kv.second);
         require_exit_msg(launcher::groupChoicesFromIni(kept).storyLead==mode,"the story lead choice is kept in the settings");
         launcher::Session nt=s2;nt.noticeToken="";require_exit_msg(launcher::groupChoicesConfig(nt).find("story_lead")==std::string::npos,"no story lead without the notice token");}
        // story_shared: the launcher's word that the group plays one shared story; written only when it is, and only with the notice token.
        {launcher::Session s2;s2.group=launcher::Group::Host;s2.server="100.70.1.2";s2.playerId=77;s2.noticeToken="token";
         require_exit_msg(launcher::groupChoicesConfig(s2).find("story_shared")==std::string::npos&&!mod::parseConfig(launcher::config(s2)).storyShared,"a group that is not one shared story does not say so");
         require_exit_msg(!mod::parseConfig(launcher::config(s2)).titleFlow,"no title flow in a group of own stories");
         s2.sharedStory=true;require_exit_msg(launcher::groupChoicesConfig(s2).find("\"story_shared\":true")!=std::string::npos&&mod::parseConfig(launcher::config(s2)).storyShared,"one shared story reaches the mod");
         {auto g=mod::parseConfig(launcher::config(s2));require_exit_msg(g.titleFlow&&g.titleFlowApply&&!g.titleFlowNewGameLab,"one shared story gets the title flow and its gate by the mod's default (owner 2026-12-16), the lab New Game never");}
         launcher::Session nt=s2;nt.noticeToken="";require_exit_msg(launcher::groupChoicesConfig(nt).find("story_shared")==std::string::npos,"no story_shared without the notice token");
         launcher::Session solo=s2;solo.group=launcher::Group::None;require_exit_msg(launcher::groupChoicesConfig(solo).empty(),"solo writes no group choices");}
        {auto bad=launcher::groupChoicesFromIni("[launcher]\nstory_lead=host\n");require_exit_msg(bad.storyLead=="each"&&launcher::groupChoicesFromIni("[launcher]\n").storyLead=="each","a story lead that is not valid, or absent, is each");}
        for(std::string mode:{"allow","ask","all"}){launcher::Session s2;s2.group=launcher::Group::Host;s2.noticeToken="token";s2.choices.storyEarly=mode;
         require_exit_msg(launcher::groupChoicesConfig(s2).find("\"story_early_finish\":\""+mode+"\"")!=std::string::npos,"the early-finish choice reaches the mod");
         std::string kept;for(auto& kv:launcher::groupChoicesPairs(s2.choices))kept=launcher::strand::iniSet(kept,"launcher",kv.first,kv.second);
         require_exit_msg(launcher::groupChoicesFromIni(kept).storyEarly==mode,"the early-finish choice is kept");}
        {launcher::Session d;d.group=launcher::Group::Join;d.server="100.70.1.2";d.playerId=77;d.noticeToken="Ab12cd34";   // the dialogs: on unless turned off, kept in the settings, never without the token
         require_exit_msg(launcher::groupChoicesConfig(d).find("\"story_dialogs\":true")!=std::string::npos&&mod::parseConfig(launcher::config(d)).storyDialogs,"the dialogs for the questions are on by default in group play");
         d.choices=launcher::groupChoicesFromIni("[launcher]\nstory_dialogs=0\n");
         require_exit_msg(!d.choices.storyDialogs&&launcher::groupChoicesConfig(d).find("\"story_dialogs\":false")!=std::string::npos&&!mod::parseConfig(launcher::config(d)).storyDialogs,"story_dialogs=0 turns them off");
         std::string kept;for(auto& kv:launcher::groupChoicesPairs(d.choices))kept=launcher::strand::iniSet(kept,"launcher",kv.first,kv.second);
         require_exit_msg(!launcher::groupChoicesFromIni(kept).storyDialogs&&launcher::groupChoicesFromIni("").storyDialogs,"the dialogs choice is kept, and absent is on");
         d.noticeToken.clear();require_exit_msg(launcher::groupChoicesConfig(d).find("story_dialogs")==std::string::npos,"not written without the notice token");}
        require_exit_msg(launcher::groupChoicesFromIni("").enemyAuthority&&launcher::groupChoicesFromIni("[launcher]\ngroup_enemy_authority=1\n").enemyAuthority&&!launcher::groupChoicesFromIni("[launcher]\ngroup_enemy_authority=0\n").enemyAuthority,"MULEs that react to every Sam: on unless the settings say 0");
        for(auto old:{"0","1"}){auto c=launcher::groupChoicesFromIni(std::string("[launcher]\ngroup_enemy_positions=")+old+"\ngroup_enemy_authority=0\n");   // a retired key in an old launcher.ini
         bool written=false;for(auto& kv:launcher::groupChoicesPairs(c))written|=kv.first=="group_enemy_positions";
         require_exit_msg(!c.enemyAuthority&&!written,"the retired MULEs in the same place is read as nothing and saved no more");}
        require_exit_msg(launcher::groupChoicesFromIni("[launcher]\nstory_early_finish=never\n").storyEarly=="allow","an unknown early-finish choice is the default");
        auto taken=launcher::groupChoicesFromIni("[launcher]\nstory_take_cases=share\nstory_finish=together\n");require_exit_msg(taken.storyFinish=="together","the story choices are read (a retired key in an old launcher.ini is ignored)");
        require_exit_msg(launcher::groupChoicesFromIni("[launcher]\nstory_finish=host\n").storyFinish=="each","a launcher.ini that says host reads as each: the hand-in is hidden until it is ready");
        auto defaulted=launcher::groupChoicesFromIni("[launcher]\nstory_finish=unknown\nstory_last_case=sometimes\nstory_delivered_cargo=\nbody_detail_metres=99999\nbody_hide_metres=abc\nspectate=2\n");
        require_exit_msg(defaulted.storyFinish=="each"&&defaulted.bodyDetail==30&&defaulted.bodyHide==0&&defaulted.spectate,"values that are not valid are the defaults");
        {auto w=launcher::groupChoicesFromIni("[launcher]\ncutscene_watch=anywhere\ncutscene_watch_metres=0\ncutscene_short_seconds=30\n");
         require_exit_msg(w.cutsceneWatch=="anywhere"&&w.cutsceneWatchMetres==0&&w.cutsceneShortSeconds==30,"the watching choices are read from launcher.ini");
         auto b=launcher::groupChoicesFromIni("[launcher]\ncutscene_watch=sideways\ncutscene_watch_metres=100001\ncutscene_short_seconds=601\n");
         require_exit_msg(b.cutsceneWatch=="auto"&&b.cutsceneWatchMetres==120&&b.cutsceneShortSeconds==15,"watching values that are not valid are the defaults");}
        {auto bad=launcher::groupChoicesFromIni("[launcher]\ncutscene_skip=players\ncutscene_vote_seconds=9\ncutscene_together=1\n");
         require_exit_msg(bad.cutsceneSkip=="each"&&bad.cutsceneVote==60,"cutscene values that are not valid are the defaults");
         bad=launcher::groupChoicesFromIni("[launcher]\ncutscene_vote_seconds=121\n");require_exit_msg(bad.cutsceneVote==60,"a limit above 120 s is the default");
         bad=launcher::groupChoicesFromIni("[launcher]\ncutscene_vote_seconds=120\n");require_exit_msg(bad.cutsceneVote==120,"120 s is taken");}
        require_exit_msg(launcher::groupChoicesFromIni("").bodyDetail==30&&launcher::groupChoicesFromIni("").spectate,"no settings at all: the defaults");
        {   // an ini from an older install (a player number, no group choice saved): the old story cargo key is ignored
            launcher::Session s;s.group=launcher::Group::Host;s.noticeToken="Ab12cd34";
            s.choices=launcher::groupChoicesFromIni("[launcher]\nplayer_id=12\nshare_story_cases=0\n");
            require_exit_msg(launcher::groupChoicesConfig(s).find("\"share_story_cases\":true")!=std::string::npos&&launcher::groupChoicesConfig(s).find("\"share_story_cases\":false")==std::string::npos,"an old share_story_cases=0 is ignored: split story cargo is always on");
            // the umbrella that held signals, shouts, rescue and lost-cargo notices is read once
            auto old=launcher::groupChoicesFromIni("[launcher]\nnew_group_features=1\n");
            require_exit_msg(old.groupSignals&&old.groupShout&&old.groupRescue&&old.lostCargoNotices&&old.groupMaterials&&old.groupSigns,"an umbrella that was on starts the boxes ticked");
            old=launcher::groupChoicesFromIni("[launcher]\nnew_group_features=1\ngroup_shout=0\n");require_exit_msg(old.groupSignals&&!old.groupShout,"their own key wins over the umbrella");
            old=launcher::groupChoicesFromIni("[launcher]\nnew_group_features=0\n");require_exit_msg(old.groupSignals&&old.groupRescue&&old.lostCargoNotices,"an umbrella that was off no longer matters: the features are on by default");
            // the one-time upgrade to the defaults (owner, 2026-12-04)
            {std::string older="[launcher]\nplayer_id=12\nstory_finish=together\ngroup_enemy_positions=0\ngroup_enemy_authority=0\nspectate=0\ngroup_bosses=0\nquick_chat=0\ngroup_signals=0\ngroup_carry=1\ngroup_scan=0\ngroup_replays=0\nhost_fights=0\ncutscene_skip=all\n";
             auto up=launcher::advice::upgradeDefaults(older);
             std::set<std::string> on(up.turnedOn.begin(),up.turnedOn.end());
             require_exit_msg(on.count("spectate")&&on.count("group_bosses")&&on.count("quick_chat")&&on.count("group_signals")&&on.count("group_enemy_authority"),"an old ini with explicit 0s: the new features are turned on and named");
             require_exit_msg(!on.count("group_carry")&&!on.count("group_scan")&&!on.count("group_replays")&&!on.count("host_fights")&&!on.count("group_fights")&&!on.count("group_shout")&&!on.count("group_enemy_positions"),"only what changed is named, and what is in development, unfinished or retired is left (the old fight lines are not the fights box)");
             auto c=launcher::groupChoicesFromIni(up.ini);
             require_exit_msg(c.spectate&&c.storyBosses&&c.groupSignals&&!c.groupScan&&!c.groupReplays&&c.storyFinish=="together"&&c.cutsceneSkip=="all","the file now has them on; the choices between ways stay as they were");
             require_exit_msg(launcher::strand::iniGet(up.ini,"launcher",launcher::advice::DefaultsKey)==launcher::advice::DefaultsVersion&&launcher::strand::iniGet(up.ini,"launcher","quick_chat")=="1","the upgrade is recorded and quick chat is on");
             {auto ownIni=std::string("[launcher]\nplayer_id=12\nstory_finish=each\nspectate=0\ngroup_bosses=0\nquick_chat=0\ngroup_signals=0\ngroup_load=0\ngroup_enemy_positions=0\ngroup_fights=0\n");
              for(auto& e:launcher::extras()){std::string k=e.key;if(k!="group_materials"&&k!="group_signs"&&k!="story_panel"&&!launcher::onUnlessOff(k)&&!launcher::launcherOnly(k))ownIni=launcher::strand::iniSet(ownIni,"launcher",k,"0");}
              auto kept=launcher::advice::upgradeDefaults(ownIni);
              require_exit_msg(kept.turnedOn.empty()&&!launcher::groupChoicesFromIni(kept.ini).groupSignals&&launcher::strand::iniGet(kept.ini,"launcher",launcher::advice::DefaultsKey)==launcher::advice::DefaultsVersion,"a player on Own pace keeps the features off, and the upgrade is recorded");}
             auto again=launcher::advice::upgradeDefaults(up.ini);require_exit_msg(again.turnedOn.empty()&&again.ini==up.ini,"a second start changes nothing");
             auto turnedOff=launcher::strand::iniSet(up.ini,"launcher","group_signals","0");auto third=launcher::advice::upgradeDefaults(turnedOff);
             require_exit_msg(third.turnedOn.empty()&&third.ini==turnedOff&&!launcher::groupChoicesFromIni(third.ini).groupSignals,"after the upgrade a choice to turn one off is kept");
             {   // version 2 (2026-12-16) added only the catcher fights, whose one box has a new key: a file recorded at 1 gets nothing named; a file at 2 is left alone
                 auto v1=launcher::strand::iniSet(older,"launcher",launcher::advice::DefaultsKey,"1");
                 auto second=launcher::advice::upgradeDefaults(v1);
                 std::set<std::string> on2(second.turnedOn.begin(),second.turnedOn.end());
                 require_exit_msg(on2.empty(),"an ini recorded at version 1 turns nothing else on: the fights box has a key of its own, which no older file has");
                 auto c2=launcher::groupChoicesFromIni(second.ini);
                 require_exit_msg(c2.fights&&!c2.spectate&&!c2.storyBosses&&!c2.groupSignals&&launcher::strand::iniGet(second.ini,"launcher",launcher::advice::DefaultsKey)==launcher::advice::DefaultsVersion,"the rest stays as the player has it and version 2 is recorded");
                 auto v2=launcher::strand::iniSet(older,"launcher",launcher::advice::DefaultsKey,"2");auto left=launcher::advice::upgradeDefaults(v2);
                 require_exit_msg(left.turnedOn.empty()&&left.ini==v2,"an ini recorded at version 2 is left alone");
                 require_exit_msg(launcher::advice::upgradeNotice({"group_fights","spectate"}).find("Fights together, Watch other players' deliveries")!=std::string::npos,"the notice names a setting by its label, the fights box among them");
             }
             auto fresh=launcher::advice::upgradeDefaults("");require_exit_msg(fresh.turnedOn.empty()&&launcher::strand::iniGet(fresh.ini,"launcher",launcher::advice::DefaultsKey)==launcher::advice::DefaultsVersion,"a new ini lists nothing and is marked");
             auto fresh3=launcher::advice::upgradeDefaults("[launcher]\ngroup_signals=0\n");require_exit_msg(fresh3.turnedOn.empty(),"a settings file that was never started lists nothing");
             auto fresh2=launcher::advice::upgradeDefaults("[launcher]\ngame=C:\\x\n");require_exit_msg(fresh2.turnedOn.empty(),"an ini that never saved a choice lists nothing");
             require_exit_msg(launcher::groupChoicesFromIni("").spectate&&launcher::groupChoicesFromIni("").groupZiplines,"absent keys are the new defaults");}
            std::string written;for(auto& kv:launcher::groupChoicesPairs(old))written+=kv.first+";";
            require_exit_msg(written.find("new_group_features")==std::string::npos&&written.find("others_death_pose")==std::string::npos,"the umbrella and the death pose are never written again");
            {launcher::Session h;h.group=launcher::Group::Host;h.server="100.70.1.2";h.playerId=77;h.noticeToken="Ab12cd34";h.choices=launcher::groupChoicesFromIni("[launcher]\nfight_handoff=1\nhost_fights=1\n");
             std::string pairs;for(auto& kv:launcher::groupChoicesPairs(h.choices))pairs+=kv.first+";";
             require_exit_msg(pairs.find("fight_handoff")==std::string::npos&&launcher::config(h).find("fight_handoff")==std::string::npos,"the removed fight hand-off box: an old file's line is ignored and never written (the shared catchers hand fights over)");
             // Boss Battle replays together is one box (v0.4.2): with the story bosses the replay is one shared story boss too
             h.choices=launcher::groupChoicesFromIni("[launcher]\ngroup_replays=1\ngroup_boss_replays=0\n");
             auto withBosses=mod::parseConfig(launcher::config(h));
             require_exit_msg(h.choices.storyBosses&&withBosses.groupReplays&&withBosses.groupBosses&&withBosses.groupBossReplays,"the replay box with story bosses on: the replay starts together and is one shared story boss (an old group_boss_replays line is ignored)");
             h.choices.storyBosses=false;auto alone=mod::parseConfig(launcher::config(h));
             require_exit_msg(alone.groupReplays&&!alone.groupBosses&&!alone.groupBossReplays,"without the story bosses the replay keeps its own life share, and the mod is never asked for the boss without them");
             h.choices.storyBosses=true;h.choices.groupReplays=false;auto off=mod::parseConfig(launcher::config(h));
             require_exit_msg(!off.groupReplays&&!off.groupBossReplays,"the box off: neither is written");
             std::string pairs2;for(auto& kv:launcher::groupChoicesPairs(h.choices))pairs2+=kv.first+";";
             require_exit_msg(pairs2.find("group_boss_replays")==std::string::npos,"the boss on demand has no launcher.ini key of its own");}}
    }
    {   // The built group features that had no control, and the key choices (group_features.h extras(), keyOptions()). Each is
        // written only where the mod's own parser accepts it, so a session never fails to start because of a choice.
        using launcher::Group;using launcher::GroupChoices;
        auto cfgOk=[&](const launcher::Session& x){try{return launcher::config(x);}catch(const std::exception& e){require_exit_msg(false,std::string("a key choice never makes a config the mod refuses: ")+e.what());}return std::string();};
        require_exit_msg(launcher::extras().size()==41,"forty-one features have a box");
        {std::set<std::string> seen;for(auto& e:launcher::extras())require_exit_msg(seen.insert(e.key).second&&(GroupChoices{}.*e.field)==e.on,std::string("one entry each, at its default: ")+e.key);}
        // what each feature needs, written out here independently of the code under test
        auto expected=[&](const std::string& key,bool token,bool handover,bool buildReceived,const GroupChoices& c){
            if(key=="group_markers"||key=="parked_vehicles"||key=="group_voidouts"||key=="group_footpaths"||key=="group_wear"||key=="group_board"||key=="group_replays"||key=="lost_cargo_notices"||key=="group_materials"||key=="group_signs")return token;
            if(key=="case_markers")return token;   // needs the case ledger, which needs the notice token
            if(key=="group_shout")return c.groupSignals;   // the mod refuses shouts without signals
            if(key=="group_ziplines")return token&&buildReceived;
            if(key=="group_load")return handover;
            return true;};   // the others need only other players shown (set), gestures nothing
        auto mod_has=[&](const mod::Config& m,const std::string& key){
            const std::map<std::string,bool> fields={{"group_markers",m.groupMarkers},{"rider_pose",m.riderPose},{"vehicle_push",m.vehiclePush},{"group_signals",m.groupSignals},{"group_shout",m.groupShout},{"group_rescue",m.groupRescue},{"lost_cargo_notices",m.lostCargoNotices},{"group_materials",m.groupMaterials},{"group_signs",m.groupSigns},{"story_panel",m.storyPanel},{"gestures",m.gestures},
                {"group_load",m.groupLoad},{"parked_vehicles",m.parkedVehicles},{"group_voidouts",m.groupVoidouts},{"group_replays",m.groupReplays},
                {"group_footpaths",m.groupFootpaths},{"group_wear",m.groupWear},{"group_ziplines",m.groupZiplines},{"group_board",m.groupBoard},{"group_pull_free",m.groupPullFree},{"group_scan",m.groupScan},
                {"group_roster",m.groupRoster},{"group_carry",m.groupCarry},{"case_markers",m.caseMarkers}};
            auto it=fields.find(key);require_exit_msg(it!=fields.end(),"known feature: "+key);return it!=fields.end()&&it->second;};
        for(auto group:{Group::Host,Group::Join})for(bool token:{false,true})for(bool build:{true,false})for(int fights=0;fights<2;++fights)for(auto& e:launcher::extras()){
            if(launcher::onUnlessOff(e.key)||launcher::launcherOnly(e.key)||launcher::veteran(e.key))continue;   // on in the mod unless written false, or the player's own in every mode: their own checks below
            launcher::Session s;s.group=group;s.server="100.70.1.2";s.playerId=77;s.noticeToken=token?"Ab12cd34":"";s.buildReceived=build;
            {for(auto& x:launcher::extras())s.choices.*x.field=false;s.choices.spectate=false;}   // one feature at a time
            s.choices.*e.field=true;s.choices.fights=fights==1;s.choices.storyBosses=false;
            std::string text;bool refused=false;mod::Config parsed;
            try{text=launcher::config(s);parsed=mod::parseConfig(text);}catch(const std::exception&){refused=true;}
            require_exit_msg(!refused,std::string("a feature never makes a config the mod refuses: ")+e.key);
            if(refused)continue;
            bool handover=token;
            bool want=expected(e.key,token,handover,build,s.choices);
            require_exit_msg(mod_has(parsed,e.key)==want,std::string("the feature reaches the mod exactly where it can work: ")+e.key);
            require_exit_msg((text.find(std::string("\"")+e.key+"\":true")!=std::string::npos)==want,std::string("written exactly where it can work: ")+e.key);
        }
        {   // no other players drawn: the config is refused before this page (the relay needs bodies), whatever is chosen
            launcher::Session zero;zero.group=Group::Host;zero.playerId=77;zero.noticeToken="Ab12cd34";zero.othersDrawn=0;zero.choices.groupScan=zero.choices.groupCarry=true;
            bool refused=false;try{launcher::config(zero);}catch(const std::exception&){refused=true;}require_exit_msg(refused,"zero bodies stays refused as before");
            require_exit_msg(launcher::groupChoicesConfig(zero).find("group_scan")==std::string::npos&&launcher::groupChoicesConfig(zero).find("group_carry")==std::string::npos,"features that need bodies are not written for zero bodies");}
        for(auto group:{Group::None,Group::Host,Group::Join}){   // "I have played this before": off is not written, on reaches the mod in every mode and alone, all of them wins over the repeated ones
            launcher::Session s;s.group=group;if(group!=Group::None){s.server="100.70.1.2";s.playerId=77;s.noticeToken="Ab12cd34";}
            const auto off=launcher::config(s);require_exit_msg(off.find("skip_")==std::string::npos&&off.find("cargo_labels")==std::string::npos&&mod::parseConfig(off).skipScenes=="off"&&mod::parseConfig(off).cargoLabels=="all","nothing goes by itself unless chosen");
            s.choices.skipBtCamera=s.choices.skipKnownScenes=true;auto m=mod::parseConfig(launcher::config(s));require_exit_msg(m.skipBtCamera&&!m.skipResults&&m.skipScenes=="repeated"&&m.cargoLabels=="all","the camera and the repeated scenes");
            s.choices.fewCargoLabels=true;require_exit_msg(mod::parseConfig(launcher::config(s)).cargoLabels=="few","one label of a kind");s.choices.noCargoLabels=true;require_exit_msg(mod::parseConfig(launcher::config(s)).cargoLabels=="none","none wins over fewer");
            s.choices.skipResults=s.choices.hideTips=s.choices.skipLoadingWait=s.choices.skipAllScenes=true;m=mod::parseConfig(launcher::config(s));require_exit_msg(m.skipBtCamera&&m.hideTips&&m.skipResults&&m.skipLoadingWait&&m.skipScenes=="all","everything goes by itself");}
        {   // all of them at once, with everything they build on, parse
            launcher::Session all;all.group=Group::Host;all.server="100.70.1.2";all.playerId=77;all.noticeToken="Ab12cd34";
            for(auto& e:launcher::extras())all.choices.*e.field=true;
            all.choices.storyBosses=all.choices.fights=true;
            auto parsed=mod::parseConfig(launcher::config(all));
            bool every=true;for(auto& e:launcher::extras())every=every&&(launcher::veteran(e.key)||launcher::onUnlessOff(e.key)||launcher::launcherOnly(e.key)||mod_has(parsed,e.key));require_exit_msg(every,"every feature at once reaches the mod");}
        {   // The switches of the group's story save are the launcher's own: on at first, kept in its settings, in no config, and no style changes them.
            launcher::GroupChoices c;require_exit_msg(c.storyCatchUp&&c.storyOffer,"both are on at first");c.storyCatchUp=c.storyOffer=false;std::string ini;
            for(auto& kv:launcher::groupChoicesPairs(c))ini=launcher::strand::iniSet(ini,"launcher",kv.first,kv.second);
            auto back=launcher::groupChoicesFromIni(ini);require_exit_msg(!back.storyCatchUp&&!back.storyOffer&&launcher::groupChoicesFromIni("").storyOffer,"they are kept");
            launcher::Session s;s.group=Group::Join;s.server="100.70.1.2";s.playerId=77;for(bool on:{true,false}){s.choices.storyCatchUp=s.choices.storyOffer=on;const auto t=launcher::config(s);
                require_exit_msg(t.find("story_catch_up")==std::string::npos&&t.find("story_offer")==std::string::npos,"the game is not told");}
            for(auto style:{launcher::advice::Style::Story,launcher::advice::Style::Together,launcher::advice::Style::Own}){launcher::advice::Set in;in.choices=c;const auto after=launcher::advice::apply(style,in).choices;require_exit_msg(!after.storyCatchUp&&!after.storyOffer,"a style leaves them");}}
        {   // The mod status screen is on in the mod unless written false, in every session: solo and group play alike.
            for(auto mode:{0,1,2}){
                launcher::Session s;s.server="100.70.1.2";s.playerId=77;s.noticeToken="Ab12cd34";
                if(mode>=1)s.group=mode==1?Group::Host:Group::Join;
                require_exit_msg(mod::parseConfig(launcher::config(s)).statusScreen&&launcher::config(s).find("status_screen")==std::string::npos,"the status screen is on by default and not written");
                require_exit_msg(mod::parseConfig(launcher::config(s)).overlay&&launcher::config(s).find("\"overlay\"")==std::string::npos,"the overlay is on by default and not written");
                require_exit_msg(mod::parseConfig(launcher::config(s)).peopleOnWay&&launcher::config(s).find("people_on_way")==std::string::npos,"people on the way are there by default and not written");
                {auto o=s;o.choices.peopleOnWay=false;const auto t=launcher::config(o);require_exit_msg(!mod::parseConfig(t).peopleOnWay&&mod::parseConfig(t).overlay,"no people on the way reaches the mod in every kind of session");}
                {const auto t=launcher::config(s);const auto m=mod::parseConfig(t);require_exit_msg(m.groupMenu&&m.groupMenuNews&&t.find("group_menu")==std::string::npos,"the group menu and its card are on by default and not written");}
                {auto o=s;o.choices.groupMenu=false;const auto m=mod::parseConfig(launcher::config(o));require_exit_msg(!m.groupMenu&&m.groupMenuNews&&m.overlay,"no group menu reaches the mod in every kind of session");}
                {auto o=s;o.choices.groupMenuNews=false;const auto m=mod::parseConfig(launcher::config(o));require_exit_msg(m.groupMenu&&!m.groupMenuNews,"no card after a start reaches the mod in every kind of session");}
                {const auto t=launcher::config(s);require_exit_msg(mod::parseConfig(t).replaceRuinedCargo&&t.find("replace_ruined_cargo")==std::string::npos,"ruined story packages can be replaced by default and nothing is written");}
                {auto o=s;o.choices.replaceRuinedCargo=false;require_exit_msg(!mod::parseConfig(launcher::config(o)).replaceRuinedCargo,"a ruined story package ends the order again in every kind of session");}
                {const auto t=launcher::config(s);require_exit_msg(mod::parseConfig(t).suitColor==-1&&t.find("suit_color")==std::string::npos,"the suit has the save's colour by default and nothing is written");}
                {auto o=s;o.choices.suitColor="16";require_exit_msg(mod::parseConfig(launcher::config(o)).suitColor==16,"the suit's colour reaches the mod in every kind of session");}
                {auto o=s;o.choices.overlay=false;const auto t=launcher::config(o);require_exit_msg(t.find("\"overlay\":false")!=std::string::npos&&!mod::parseConfig(t).overlay&&mod::parseConfig(t).statusScreen,"the overlay turned off reaches the mod in every kind of session");}
                s.choices.statusScreen=false;
                const std::string text=launcher::config(s);
                require_exit_msg(text.find("\"status_screen\":false")!=std::string::npos&&!mod::parseConfig(text).statusScreen,"turned off, it reaches the mod in every kind of session");}}
        {   // The player's own look: on in the mod unless written false, in every session; the account and the other-player's-save fact only when known.
            for(auto mode:{0,1,2}){
                launcher::Session s;s.server="100.70.1.2";s.playerId=77;s.noticeToken="Ab12cd34";
                if(mode>=1)s.group=mode==1?Group::Host:Group::Join;
                {const auto t=launcher::config(s);const auto m=mod::parseConfig(t);require_exit_msg(m.keepOwnLook&&!m.lookFromOther&&m.lookPlayer==0&&t.find("keep_own_look")==std::string::npos&&t.find("look_")==std::string::npos,"the own look is on by default and nothing is written");}
                s.account=76561;{const auto m=mod::parseConfig(launcher::config(s));require_exit_msg(m.keepOwnLook&&m.lookPlayer==76561&&!m.lookFromOther,"the account reaches the mod; an own save is not told as another's");}
                s.lookFromOther=true;{const auto m=mod::parseConfig(launcher::config(s));require_exit_msg(m.keepOwnLook&&m.lookPlayer==76561&&m.lookFromOther,"a start from another player's save is told to the mod");}
                s.choices.keepOwnLook=false;
                {const auto t=launcher::config(s);require_exit_msg(t.find("\"keep_own_look\":false")!=std::string::npos&&!mod::parseConfig(t).keepOwnLook&&t.find("look_")==std::string::npos,"turned off, it reaches the mod and nothing else about the look is written");}}}
        {   // Joiner cargo: the host save's id reaches the mod, as origin and generation, only in group play and only when this start loads the host's save as taken.
            for(auto mode:{0,1,2}){
                launcher::Session s;s.server="100.70.1.2";s.playerId=77;s.noticeToken="Ab12cd34";
                if(mode>=1)s.group=mode==1?Group::Host:Group::Join;
                {const auto t=launcher::config(s);const auto m=mod::parseConfig(t);require_exit_msg(m.joinerOrigin.empty()&&m.joinerGeneration.empty()&&t.find("joiner_")==std::string::npos,"an own save says nothing of a host save");}
                s.hostGeneration="1a2b3c4d-244349";
                const auto t=launcher::config(s);const auto m=mod::parseConfig(t);
                if(mode==0)require_exit_msg(t.find("joiner_")==std::string::npos,"a solo start never says it");
                else require_exit_msg(m.joinerOrigin=="host-save"&&m.joinerGeneration=="1a2b3c4d-244349","a start from the host's save names its origin and the host save");
                // The player's standing answer: written only when it is not `ask`, in group play, with or without a host save.
                s.hostGeneration.clear();
                for(const char* pick:{"host","order","merge"}){s.choices.joinerCargo=pick;const auto u=launcher::config(s);const auto n=mod::parseConfig(u);
                    require_exit_msg(mode==0?u.find("joiner_cargo")==std::string::npos:(n.joinerCargo==pick&&n.joinerOrigin.empty()),"the player's standing answer to the joiner question reaches the mod in group play only");}
                s.choices.joinerCargo="ask";require_exit_msg(launcher::config(s).find("joiner_cargo")==std::string::npos,"asking is the default and is not written");}
            {std::string ini;GroupChoices set;set.joinerCargo="order";for(auto& kv:launcher::groupChoicesPairs(set))ini=launcher::strand::iniSet(ini,"launcher",kv.first,kv.second);
             require_exit_msg(launcher::groupChoicesFromIni(launcher::strand::iniSet(ini,"launcher","suit_color","13")).suitColor=="13"&&launcher::groupChoicesFromIni(launcher::strand::iniSet(ini,"launcher","suit_color","17")).suitColor=="game"&&launcher::groupChoicesFromIni(ini).suitColor=="game","the suit's colour is kept, and a value that is none is the save's");
             require_exit_msg(launcher::groupChoicesFromIni(ini).joinerCargo=="order"&&launcher::groupChoicesFromIni(launcher::strand::iniSet(ini,"launcher","joiner_cargo","everything")).joinerCargo=="ask"&&launcher::groupChoicesFromIni("").joinerCargo=="ask","the standing answer is kept in launcher.ini; a value that is not one of them asks");}}
        {   // a solo config never gets them
            launcher::Session solo;for(auto& e:launcher::extras())if(!launcher::veteran(e.key))solo.choices.*e.field=true;launcher::Session plain;
            require_exit_msg(launcher::config(solo)==launcher::config(plain),"the group features leave a solo config unchanged");}
        {   // kept in launcher.ini, and an invalid value is the default
            GroupChoices set;for(auto& e:launcher::extras())set.*e.field=true;set.routeKey=0x77;set.jobBoardKey=0x4a;set.hostileKey=0x73;set.cutsceneWindow=300;
            std::string ini;for(auto& kv:launcher::groupChoicesPairs(set))ini=launcher::strand::iniSet(ini,"launcher",kv.first,kv.second);
            auto back=launcher::groupChoicesFromIni(ini);bool all=true;for(auto& e:launcher::extras())all=all&&back.*e.field;
            require_exit_msg(all&&back.routeKey==0x77&&back.jobBoardKey==0x4a&&back.hostileKey==0x73&&back.cutsceneWindow==300,"the features and keys are kept in the settings");
            require_exit_msg(ini.find("route_record_key=F8")!=std::string::npos&&ini.find("hostile_key=F4")!=std::string::npos&&ini.find("job_board_key=J")!=std::string::npos,"keys are kept by name");
            auto bad=launcher::groupChoicesFromIni("[launcher]\nroute_record_key=off\njob_board_key=Q\nhostile_key=999\ncutscene_window_seconds=9\ngroup_scan=2\n");
            require_exit_msg(bad.routeKey==0x4b&&bad.jobBoardKey==0x51&&bad.hostileKey==0&&bad.cutsceneWindow==120&&!bad.groupScan,"the route key is never off; an unknown key or a window out of range is the default");
            require_exit_msg(launcher::groupChoicesFromIni("[launcher]\ncutscene_window_seconds=600\n").cutsceneWindow==600&&launcher::groupChoicesFromIni("[launcher]\ncutscene_window_seconds=601\n").cutsceneWindow==120,"the cutscene window is 10 to 600");}
        {   // the cutscene window reaches the mod with the token only, and the default is not written
            launcher::Session s;s.group=Group::Host;s.server="100.70.1.2";s.playerId=77;s.noticeToken="Ab12cd34";auto before=cfgOk(s);
            s.choices.cutsceneWindow=300;auto parsed=mod::parseConfig(cfgOk(s));require_exit_msg(parsed.cutsceneWindowSeconds==300,"the cutscene window reaches the mod");
            s.choices.cutsceneWindow=120;require_exit_msg(cfgOk(s)==before,"the default window is not written");
            s.choices.cutsceneWindow=601;require_exit_msg(cfgOk(s)==before,"a window the mod would refuse is not written");
            s.choices.cutsceneWindow=300;s.noticeToken="";launcher::Session none=s;none.choices=GroupChoices{};require_exit_msg(cfgOk(s)==cfgOk(none),"and not without the token");}
        // ---- the three key choices
        require_exit_msg(launcher::parseKey("K",0)==0x4b&&launcher::parseKey("F8",0)==0x77&&launcher::parseKey("off",9)==0&&launcher::parseKey("nonsense",9)==9&&launcher::parseKey("",9)==9,"keys are read by name");
        for(auto& o:launcher::keyOptions()){require_exit_msg(launcher::parseKey(o.name,0)==o.vk&&launcher::keyName(o.vk)==o.name&&o.vk>0&&o.vk<0xff,std::string("a key round trips: ")+o.name);
            require_exit_msg(o.vk!=0x1b&&o.vk>6&&!(o.vk>=0x10&&o.vk<=0x12)&&!(o.vk>=0xa0&&o.vk<=0xa5),std::string("no mouse button, modifier or Esc: ")+o.name);}
        require_exit_msg(launcher::keyName(0)=="off"&&launcher::keyName(0x01)=="off","off is 0");
        require_exit_msg(launcher::keyUse(0x48,0).find("hand")!=std::string::npos&&launcher::keyUse(0x4b,0x4b).empty()&&!launcher::keyUse(0x4b,0).empty()&&launcher::keyUse(0x51,0).empty()&&launcher::keyUse(0,0).empty()&&launcher::keyUse(0x78,0)=="giving back put-aside cargo","a key the mod uses is named (F9 by what it does now, not the retired lobby), its own default is not a conflict");
        for(unsigned vk:{0x71u,0x4au,0x78u})require_exit_msg(!launcher::routeKeyUsable(vk,0)&&!launcher::routeKeyUsable(vk,0x48),"the mod refuses this route key");
        require_exit_msg(launcher::routeKeyUsable(0x48,0)&&!launcher::routeKeyUsable(0x48,0x48)&&launcher::routeKeyUsable(0x77,0x48)&&!launcher::routeKeyUsable(0,0)&&launcher::routeKeyUsable(0x48,0x47)&&!launcher::routeKeyUsable(0x47,0x47),"the hand-over key is refused as the route key only with cargo hand-over; off is never written");
        for(auto group:{Group::None,Group::Host}){
            launcher::Session s;s.group=group;if(group!=Group::None){s.server="100.70.1.2";s.playerId=77;s.noticeToken="Ab12cd34";}
            auto before=cfgOk(s);
            s.choices.routeKey=0x77;auto parsed=mod::parseConfig(cfgOk(s));require_exit_msg(parsed.routeRecordKey==0x77,"the route key reaches the mod, in every kind of session");
            s.choices.routeKey=0x4b;require_exit_msg(cfgOk(s)==before,"the default route key is not written");
            for(unsigned bad:{0x71u,0x4au,0x78u,0u}){s.choices.routeKey=bad;require_exit_msg(cfgOk(s)==before,"a route key the mod would refuse is not written");}
            s.choices.routeKey=0x48;bool handoverOn=group!=Group::None;
            parsed=mod::parseConfig(cfgOk(s));require_exit_msg(parsed.routeRecordKey==(handoverOn?0x4bu:0x48u),"H is the route key unless cargo hand-over has it");
        }
        {   // the job board key needs jobs, the shove key needs hostile mode: the config built so far decides
            launcher::Session s;s.group=Group::Host;s.server="100.70.1.2";s.playerId=77;s.noticeToken="Ab12cd34";s.choices.jobBoardKey=0x77;s.choices.hostileKey=0x73;
            auto plain=cfgOk(s);auto parsed=mod::parseConfig(plain);require_exit_msg(!parsed.jobs&&parsed.jobBoardKey==0&&parsed.hostileKey==0&&plain==cfgOk(launcher::Session{s}),"neither key is written without jobs");
            require_exit_msg(launcher::keyChoicesConfig(s,"{}").empty()&&launcher::keyChoicesConfig(s,"{\"jobs\":false}").empty(),"no jobs, no keys");
            require_exit_msg(launcher::keyChoicesConfig(s,"{\"jobs\":true}")==",\"job_board_key\":119","the job board key goes with jobs");
            require_exit_msg(launcher::keyChoicesConfig(s,"{\"jobs\":true,\"hostile\":true}")==",\"job_board_key\":119,\"hostile_key\":115","the shove key goes with hostile mode");
            require_exit_msg(launcher::keyChoicesConfig(s,"{\"hostile\":true}")==",\"hostile_key\":115","the shove key is judged by hostile mode alone, the mod then refuses a missing jobs");
            launcher::Session none=s;none.group=Group::None;require_exit_msg(launcher::keyChoicesConfig(none,"{\"jobs\":true}").empty(),"outside group play nothing is written");
            s.publishJobs=true;s.jobToken="Tok12345";parsed=mod::parseConfig(cfgOk(s));
            require_exit_msg(parsed.jobs&&parsed.jobBoardKey==0x77&&parsed.hostileKey==0,"with publishing on, the job board key reaches the mod and the shove key waits for hostile mode");
            s.choices.jobBoardKey=0;require_exit_msg(mod::parseConfig(cfgOk(s)).jobBoardKey==0,"off is not written");
            {   // The rule open_play: jobs, the finder and (where everyone may publish) the Strandbox, with no setting of the player's.
                auto o=s;o.publishJobs=false;o.jobToken="Tok12345";o.jobActions="boss";o.jobHostile=true;auto off=mod::parseConfig(cfgOk(o));
                require_exit_msg(!off.jobFinder&&!off.jobs,"without the rule a token alone turns nothing on");
                o.openPlay=true;auto on=mod::parseConfig(cfgOk(o));
                require_exit_msg(on.jobFinder&&on.jobs&&on.playKey==0x7a&&!on.strandbox&&on.jobActions=="boss"&&on.jobArenaBosses&&on.hostile&&on.hostileDamage=="stamina"&&on.hostileKey!=0,"the rule turns jobs and the finder on");
                for(auto& w:launcher::onlinesave::Ways){o.playAs=w.key;require_exit_msg(mod::parseConfig(cfgOk(o)).playAs==w.key,"what the player came for reaches the game");}
                o.openPublish=true;o.openJob="abcdef012345";on=mod::parseConfig(cfgOk(o));require_exit_msg(on.strandbox&&on.strandboxKey!=0&&on.jobOpen=="abcdef012345","where everyone may publish, the Strandbox too; a job link reaches the game");
                o.publishJobs=true;on=mod::parseConfig(cfgOk(o));require_exit_msg(on.jobFinder&&on.strandbox,"beside the player's own publishing setting nothing is written twice");
                o.jobToken.clear();require_exit_msg(!mod::parseConfig(cfgOk(o)).jobFinder,"no token, no finder");
                launcher::strand::Policy p;p.settings={{"open_play","on","off",""},{"jobs","everyone","members",""}};launcher::Session u;launcher::strand::usePolicy(u,p);
                require_exit_msg(u.openPlay&&u.openPublish,"the rule is read");p.settings[1].value="members";launcher::strand::usePolicy(u,p);require_exit_msg(u.openPlay&&!u.openPublish,"members only: no Strandbox by the rule");}
        }
    }
    {   // The hand-over key and Strandbox's key: two more pickers beside the route, job board and shove keys (group_features.h). Each is
        // written only where the mod's own parser accepts it, so a choice never fails a start, and the default config is unchanged.
        using launcher::Group;using launcher::GroupChoices;
        auto cfgOk=[&](const launcher::Session& x){try{return launcher::config(x);}catch(const std::exception& e){require_exit_msg(false,std::string("a key choice never makes a config the mod refuses: ")+e.what());}return std::string();};
        auto session=[&](bool token){launcher::Session s;s.group=Group::Host;s.server="100.70.1.2";s.playerId=77;s.noticeToken=token?"Ab12cd34":"";return s;};
        auto s=session(true);auto before=cfgOk(s);
        require_exit_msg(mod::parseConfig(before).groupHandover&&mod::parseConfig(before).handoverKey==0x48&&before.find("\"handover_key\":72")!=std::string::npos,"the default hand-over key is H, as before");
        s.choices.handoverKey=0x47;require_exit_msg(mod::parseConfig(cfgOk(s)).handoverKey==0x47,"a chosen hand-over key reaches the mod");
        s.choices.handoverKey=0x48;require_exit_msg(cfgOk(s)==before,"the default choice writes what it always wrote");
        // keys the mod refuses for hand-over stay H: J riding along, N blood, B ping, P server page, the route key K, and a game key
        for(unsigned bad:{0x4au,0x4eu,0x42u,0x50u,0x4cu,0x58u,0x59u,0x4bu,0u,0x100u}){s.choices.handoverKey=bad;require_exit_msg(cfgOk(s)==before,"a hand-over key the mod would refuse is not written, H stays");}
        {   // the route key and the hand-over key never take the same key: the later conflict goes back to its default
            auto t=session(true);t.choices.routeKey=0x77;t.choices.handoverKey=0x77;auto p=mod::parseConfig(cfgOk(t));
            require_exit_msg(p.routeRecordKey==0x4b&&p.handoverKey==0x77,"one key chosen for both: the hand-over key keeps it, the route key goes back to K");
            t.choices.routeKey=0x48;t.choices.handoverKey=0x77;p=mod::parseConfig(cfgOk(t));require_exit_msg(p.routeRecordKey==0x48&&p.handoverKey==0x77,"H is free for the route key once hand-over moved");
            t.choices.routeKey=0x4b;t.choices.handoverKey=0x4b;p=mod::parseConfig(cfgOk(t));require_exit_msg(p.routeRecordKey==0x4b&&p.handoverKey==0x48,"K for hand-over while K records routes: hand-over stays H");
            auto off=session(false);off.choices.handoverKey=0x77;   // without the notice token there is no hand-over
            auto text=cfgOk(off);require_exit_msg(text.find("handover_key")==std::string::npos&&!mod::parseConfig(text).groupHandover,"no hand-over, no hand-over key");
        }
        {auto t=session(true);t.serverTestMode=true;t.choices.handoverKey=0x55;auto p=mod::parseConfig(cfgOk(t));require_exit_msg(p.groupHandover&&p.handoverKey==0x48&&p.testMode.on,"test mode's crate key U is not taken for hand-over");
         t.serverTestMode=false;p=mod::parseConfig(cfgOk(t));require_exit_msg(p.handoverKey==0x55,"U is fine without test mode");}
        // Strandbox's key: with publishing only, F6 unless chosen, 0 (F7 only) when off
        auto pub=session(true);pub.publishJobs=true;pub.jobToken="Tok12345";
        require_exit_msg(mod::parseConfig(cfgOk(pub)).strandboxKey==mod::StrandboxKey&&cfgOk(pub).find("\"strandbox_key\":117")!=std::string::npos,"the default Strandbox key is F6, as before");
        pub.choices.strandboxKey=0x77;require_exit_msg(mod::parseConfig(cfgOk(pub)).strandboxKey==0x77,"a chosen Strandbox key reaches the mod");
        pub.choices.strandboxKey=0;{auto t=cfgOk(pub);auto p=mod::parseConfig(t);require_exit_msg(p.strandbox&&p.strandboxKey==0&&t.find("\"strandbox_key\":0")!=std::string::npos,"off writes 0: Strandbox from F7 only");}
        pub.choices.strandboxKey=0x100;require_exit_msg(mod::parseConfig(cfgOk(pub)).strandboxKey==mod::StrandboxKey,"a value outside the keys is F6");
        {auto t=session(true);t.choices.strandboxKey=0x77;auto text=cfgOk(t);require_exit_msg(text.find("strandbox")==std::string::npos,"no publishing, no Strandbox key");}
        // launcher.ini
        {GroupChoices set;set.handoverKey=0x47;set.strandboxKey=0;std::string ini;for(auto& kv:launcher::groupChoicesPairs(set))ini=launcher::strand::iniSet(ini,"launcher",kv.first,kv.second);
         auto back=launcher::groupChoicesFromIni(ini);
         require_exit_msg(back.handoverKey==0x47&&back.strandboxKey==0&&ini.find("handover_key=G")!=std::string::npos&&ini.find("strandbox_key=off")!=std::string::npos,"both keys are kept by name, and Strandbox's off is kept");
         auto bad=launcher::groupChoicesFromIni("[launcher]\nhandover_key=off\nstrandbox_key=999\n");
         require_exit_msg(bad.handoverKey==0x48&&bad.strandboxKey==0x75,"hand-over is never off; an unknown Strandbox key is F6");
         require_exit_msg(launcher::groupChoicesFromIni("[launcher]\n").handoverKey==0x48&&launcher::groupChoicesFromIni("[launcher]\n").strandboxKey==0x75,"missing keys are the defaults");}
        // the note under the lists
        {GroupChoices c;require_exit_msg(launcher::keyNote(c).empty(),"the defaults need no note");
         c.handoverKey=0x4a;require_exit_msg(launcher::keyNote(c).find("Hand-over key: J cannot be used")!=std::string::npos&&launcher::keyNote(c).find("keeps H")!=std::string::npos,"a refused hand-over key is named, with what stays");
         c=GroupChoices{};c.routeKey=c.handoverKey=0x77;require_exit_msg(launcher::keyNote(c).find("Route key: F8 is also the hand-over key")!=std::string::npos,"one key for both is named");
         c=GroupChoices{};c.strandboxKey=0x48;require_exit_msg(launcher::keyNote(c).find("Strandbox key: H is also")!=std::string::npos,"Strandbox on H clashes with hand-over");
         c=GroupChoices{};c.jobBoardKey=c.hostileKey=0x73;require_exit_msg(launcher::keyNote(c).find("Shove key: F4 is also the Job board key")!=std::string::npos,"two choices on one key are named");
         c=GroupChoices{};c.strandboxKey=0;require_exit_msg(launcher::keyNote(c).empty(),"Strandbox off needs no note");}
    }
    // Setup from the launcher: install_test.cpp (the shared install core).
    std::cout<<"PASS: launcher solo and group config, invites, safe release startup, isolated backups and diagnostics\n";
}
