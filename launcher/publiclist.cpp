// The main server (publiclist.h). Mutants: MUTANT_PUBLIST_* (publiclist_test.cpp must fail on each).
#include "../core/api.h"
#include "publiclist.h"
#include "strand.h"
#include "../common/json.h"
#include "../common/utf8.h"
#include "../mod/route.h"
#include <algorithm>
#include <cctype>
#include <stdexcept>

namespace launcher::publiclist {
namespace {
bool token(const std::string& s,size_t min,size_t max) {
    if(s.size()<min||s.size()>max)return false;
    for(unsigned char c:s)if(!((c>='a'&&c<='z')||(c>='A'&&c<='Z')||(c>='0'&&c<='9')||c=='-'||c=='_'))return false;
    return true;
}
bool hex(const std::string& s,size_t length) {
    if(s.size()!=length)return false;
    for(unsigned char c:s)if(!((c>='0'&&c<='9')||(c>='a'&&c<='f')||(c>='A'&&c<='F')))return false;
    return true;
}
}

bool publicAddress(const std::string& s,bool loopback) {
    unsigned octets[4]{};size_t pos=0;
    for(int i=0;i<4;++i) {
        size_t start=pos;unsigned n=0;
        while(pos<s.size()&&s[pos]>='0'&&s[pos]<='9'){n=n*10+unsigned(s[pos++]-'0');if(n>255)return false;}
        if(pos==start||pos-start>3||(pos-start>1&&s[start]=='0'))return false;
        octets[i]=n;if(i<3){if(pos>=s.size()||s[pos++]!='.')return false;}
    }
    if(pos!=s.size())return false;
#ifdef MUTANT_PUBLIST_PUBLIC_ADDRESS
    return true;
#endif
    const auto a=octets[0],b=octets[1],c=octets[2];
    if(a==127)return loopback;
    return a!=0&&a!=10&&a<224&&!(a==100&&b>=64&&b<=127)&&!(a==169&&b==254)&&!(a==172&&b>=16&&b<=31)&&!(a==192&&(b==168||b==0||b==2))&&
        !(a==198&&(b==18||b==19||(b==51&&c==100)))&&!(a==203&&b==0&&c==113);
}

namespace { std::optional<Server> testMain; }
bool useMain(const std::string& text){
    std::vector<std::string> v{""};for(char c:text)if(c==':')v.push_back("");else v.back()+=c;
    if(v.size()!=4||!hex(v[3],16)||v[1].empty()||v[1].size()>5||v[1].find_first_not_of("0123456789")!=std::string::npos)return false;
    Server s;s.address=v[0];s.port=s.relayPort=unsigned(std::stoul(v[1]));s.prefix=v[2];s.id=v[3];s.name="Test";s.capacity=1;testMain=s;return true;}
Server mainServer(){
    if(testMain)return *testMain;
    Server s;s.id="58ae3eea56e51133";s.name="OpenStrand";s.address="149.28.170.93";s.prefix="public";s.port=s.relayPort=49100;s.capacity=1;return s;}
MainNow readMain(Server s,const std::string& body,int64_t ms){
    MainNow m;m.server=std::move(s);
    try{const auto p=strand::parsePolicy(body);
        if(p.server!=m.server.id){m.why="The server at the main address is another one. Check for an update of OpenStrand.";return m;}
        if(!p.keys()){m.why="The main server's rules cannot be used for playing online now.";return m;}
        m.server.reached=true;m.server.pingMs=int(ms);m.openPlay=p.value("open_play")=="on";
        const auto v=json::parse(body);if(v.get("online").get("count").kind()==json::Value::Int)m.online=int(std::clamp<int64_t>(v.get("online").get("count").integer(),0,100000));
    }catch(const std::exception&){m.why="The main server gave an answer this version cannot read. Check for an update of OpenStrand.";}
    return m;}
Day readDay(const std::string& body){
    try{const auto v=json::parseFile(body,4u<<20);const auto& t=v.get("today");const std::string id=t.get("id").string();
        if(id.size()!=12||id.find_first_not_of("0123456789abcdefghijklmnopqrstuvwxyz")!=std::string::npos)return {};
        for(auto& j:v.get("jobs").items())if(j.get("id").string()==id){
            Day d{id,unicode::playerTextOf(j.get("name").string(),64),{}};if(d.name.empty())return {};
            if(const auto& b=t.get("board").items();!b.empty()){const std::string who=unicode::playerTextOf(b[0].get("name").string(),32);
                if(!who.empty())d.best=who+", "+(b[0].has("points")?std::to_string(b[0].get("points").integer())+" points":mod::route::clock(uint64_t(std::max<int64_t>(0,b[0].get("ms").integer()))));}
            return d;}
    }catch(const std::exception&){}
    return {};}
MainNow lookAtMain(const Clock& clock,unsigned timeoutMs){
    MainNow m;m.server=mainServer();
    strand::Target t;t.address=m.server.address;t.port=m.server.port;t.prefix=m.server.prefix;
    strand::Http h;const auto from=clock();
    if(!strand::transport(t,timeoutMs)("GET","/"+m.server.prefix+api::Policy,{},"",h)||h.status!=200){m.why="The main server does not answer. Check your internet connection, or try again in a few minutes.";return m;}
    auto now=readMain(m.server,h.body,clock()-from);
    if(now.why.empty()&&now.openPlay){strand::Http jobs;if(strand::transport(t,timeoutMs)("GET","/"+m.server.prefix+api::Jobs+"?sort=new",{},"",jobs)&&jobs.status==200)now.day=readDay(jobs.body);}
    return now;}
std::string mainLine(const MainNow& m){
    if(!m.why.empty())return m.why;
    return (m.online<0?std::string("Online"):m.online==0?std::string("Nobody is playing right now. Be the first"):std::to_string(m.online)+" playing now")+", "+std::to_string(std::max(0,m.server.pingMs))+" ms";}
std::string jobLink(const std::string& text){
    std::string s=text;while(!s.empty()&&std::isspace(static_cast<unsigned char>(s.back())))s.pop_back();while(!s.empty()&&std::isspace(static_cast<unsigned char>(s.front())))s.erase(0,1);
    for(const char* head:{"openstrand://job/","https://openstrand-mod.github.io/openstrand/join/#job=","https://openstrand-mod.github.io/openstrand/join#job="}){const std::string h=head;
        if(s.compare(0,h.size(),h)!=0)continue;
        s.erase(0,h.size());if(s.size()>12&&s[12]=='/')s.resize(12);   // what comes after the id is its name, for who reads the link
        return s.size()==12&&s.find_first_not_of("0123456789abcdefghijklmnopqrstuvwxyz")==std::string::npos?s:std::string();}
    return {};}
std::string jobLinkOf(const std::string& id){return "https://openstrand-mod.github.io/openstrand/join/#job="+id;}
std::string cannotJoin(const Server& s) {
#ifndef MUTANT_PUBLIST_UNREACHED
    if(!s.reached)return "The server did not answer the launcher, so it is not offered. Try again in a moment.";
#endif
#ifndef MUTANT_PUBLIST_FULL
    if(s.players>=s.capacity)return "This server is full.";
#endif
    return {};
}
Session join(const Server& s,Session mine,const Options& options) {
    auto why=cannotJoin(s);
    if(!why.empty())throw std::runtime_error(why);
    if(!publicAddress(s.address,options.loopback)||s.port<1||s.port>65535||s.relayPort<1||s.relayPort>65535||!token(s.prefix,0,64)||!hex(s.id,16))
        throw std::runtime_error("This is not a public server's address. It is not joined.");
    mine.group=Group::Join;
    mine.server=s.address;
    uint32_t key=uint32_t(std::stoul(s.id.substr(0,8),nullptr,16));   // the session number of the game's config: names the server, grants nothing
    mine.secret=key?key:1;
    mine.listed={true,s.port,s.relayPort,s.prefix};
#ifdef MUTANT_PUBLIST_JOIN_ONLY
    mine.name=s.name.substr(0,32);   // a server choosing the player's name
#endif
    // The production schema decides. A server that takes keys gives the game its relay token just before the launch, so
    // a prefix that cannot be a relay key (empty, or longer than 32) is checked with a token in place.
    auto check=mine;check.relayToken="checked";config(check);
    return mine;
}
}
