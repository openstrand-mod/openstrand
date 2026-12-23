// The Public servers list core (publiclist.h). Mutants: MUTANT_PUBLIST_* (publiclist_test.cpp must fail on each).
#include "../core/api.h"
#include "publiclist.h"
#include "strand.h"
#include "../common/json.h"
#include "../common/utf8.h"
#include "../mod/route.h"
#include <algorithm>
#include <cctype>
#include <cstdio>
#include <set>
#include <sstream>
#include <stdexcept>

namespace launcher::publiclist {
namespace {
bool digits(const std::string& s,size_t max) {
    return !s.empty()&&s.size()<=max&&std::all_of(s.begin(),s.end(),[](unsigned char c){return c>='0'&&c<='9';});
}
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
// The directory's own text rule: nonempty UTF-8 of at most `max` bytes without control characters.
bool text(const json::Value& v,size_t max) {
    if(!v.isString()||v.string().empty()||v.string().size()>max)return false;
#ifdef MUTANT_PUBLIST_TEXT
    return true;
#else
    return unicode::validText(v.string());   // the same rule as the directory's (common/utf8.h)
#endif
}
std::string trimmed(const std::string& s) {
    auto a=s.find_first_not_of(" \t\r\n"),b=s.find_last_not_of(" \t\r\n");
    return a==std::string::npos?std::string():s.substr(a,b-a+1);
}
bool integer(const json::Value& row,const char* key,int64_t min,int64_t max,int64_t& out) {
    auto& v=row.get(key);
    if(!v.isInt()||v.integer()<min||v.integer()>max)return false;
    out=v.integer();return true;
}
// One list row. false: the row is not what the directory enforces for a listing, or lacks its own list fields.
bool row(const json::Value& r,const Options& options,Server& s) {
    if(!r.isObject())return false;
    std::set<std::string> seen;
    for(auto& m:r.members())if(!seen.insert(m.first).second)return false;   // a repeated key
    for(auto key:{"format","server_id","name","address","port","relay_port","prefix","region","preset","version","players","capacity","owner_key","last_seen","expires_at"})
        if(!seen.count(key))return false;
    int64_t format=0,port=0,relay=0,players=0,capacity=0,seen_=0,expires=0;
    bool valid=integer(r,"format",1,1,format)&&integer(r,"port",1,65535,port)&&integer(r,"relay_port",1,65535,relay)&&
        integer(r,"capacity",1,4096,capacity)&&integer(r,"players",0,capacity,players)&&integer(r,"last_seen",0,INT64_MAX,seen_)&&integer(r,"expires_at",0,INT64_MAX,expires);
    valid=valid&&r.get("server_id").isString()&&hex(r.get("server_id").string(),16)&&text(r.get("name"),64)&&
        r.get("address").isString()&&publicAddress(r.get("address").string(),options.loopback)&&
        r.get("prefix").isString()&&token(r.get("prefix").string(),0,64)&&text(r.get("region"),32)&&
        r.get("preset").isString()&&(r.get("preset").string()=="friends"||r.get("preset").string()=="solo"||r.get("preset").string()=="public")&&
        text(r.get("version"),64)&&r.get("owner_key").isString()&&hex(r.get("owner_key").string(),64);
#ifdef MUTANT_PUBLIST_SCHEMA
    valid=r.isObject();
#endif
    if(!valid)return false;
    s=Server();
    s.id=r.get("server_id").string();s.name=r.get("name").string();s.address=r.get("address").string();s.prefix=r.get("prefix").string();
    s.region=r.get("region").string();s.preset=r.get("preset").string();s.version=r.get("version").string();s.ownerKey=r.get("owner_key").string();
    s.port=unsigned(port);s.relayPort=unsigned(relay);s.players=int(players);s.capacity=int(capacity);s.expiresAt=expires;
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

std::string directoryAddress(const std::string& setting,std::string& why) {
    why.clear();
    auto s=trimmed(setting);
    if(s.empty()){why="No directory address is set.";return {};}
    auto bad=[&](const char* reason){why=reason;return std::string();};
    if(s.size()>MaxSetting)return bad("The directory address is too long.");
    size_t at=s.compare(0,7,"http://")==0?7:s.compare(0,8,"https://")==0?8:0;
    if(!at)return bad("The directory address must start with http:// or https://.");
#ifndef MUTANT_PUBLIST_ADDRESS
    auto slash=s.find('/',at);
    auto authority=s.substr(at,slash==std::string::npos?std::string::npos:slash-at);
    auto colon=authority.find(':');
    auto host=authority.substr(0,colon);
    if(host.empty()||host.front()=='.'||host.front()=='-'||host.back()=='-'||host.find("..")!=std::string::npos)return bad("The directory address has no usable host name.");
    for(unsigned char c:host)if(!(std::isalnum(c)||c=='.'||c=='-'))return bad("The directory address must be a host name or numeric IPv4 address, without a user name.");
    if(colon!=std::string::npos){auto port=authority.substr(colon+1);if(!digits(port,5)||std::stoul(port)<1||std::stoul(port)>65535)return bad("The directory address has an invalid port.");}
    if(slash!=std::string::npos)for(unsigned char c:s.substr(slash))
        if(!(std::isalnum(c)||c=='/'||c=='_'||c=='-'||c=='.'||c=='~'))return bad("The directory address has no query, fragment or odd characters: only the host and a path.");
    if(slash!=std::string::npos&&(s.substr(slash).find("/.")!=std::string::npos||s.substr(slash).find("//")!=std::string::npos))return bad("The directory address has no dot segments or empty path parts.");
#endif
    while(s.size()>at&&s.back()=='/')s.pop_back();
    return s;
}
std::string listUrl(const std::string& directory) {return directory+"/v1/servers";}

namespace {
std::string encoded(const std::string& s) {
#ifdef MUTANT_PUBLIST_PLACE_URL
    return s;
#endif
    std::string out;
    for(unsigned char c:s){
        if((c>='a'&&c<='z')||(c>='A'&&c<='Z')||(c>='0'&&c<='9')||c=='-'||c=='.'||c=='_'||c=='~')out.push_back(char(c));
        else{char b[4];std::snprintf(b,sizeof b,"%%%02X",c);out+=b;}
    }
    return out;
}
}
std::string placeUrl(const std::string& directory,const std::string& region,const std::string& version) {
    if(!text(json::Value(region),32))throw std::runtime_error("That region cannot be asked for.");
    if(!text(json::Value(version),64))throw std::runtime_error("This launcher's version cannot be sent to a directory.");
    return directory+"/v1/place?region="+encoded(region)+"&version="+encoded(version);
}

std::string settingFromIni(const std::string& ini) {
    std::istringstream in(ini);std::string line;bool inside=false;
    while(std::getline(in,line)) {
        line=trimmed(line);
        if(!line.empty()&&line[0]=='['){inside=line=="[launcher]";continue;}
        auto eq=line.find('=');
        if(inside&&eq!=std::string::npos&&trimmed(line.substr(0,eq))=="directory")return trimmed(line.substr(eq+1));
    }
    return {};
}
std::vector<std::pair<std::string,std::string>> settingPairs(const std::string& directory) {return {{"directory",directory}};}

List parseList(const std::string& body,const Options& options) {
    if(body.size()>MaxBytes)throw std::runtime_error("The directory's list is too large.");
    json::Value v;
    try{v=json::parseFile(body,MaxBytes);}catch(const std::exception&){throw std::runtime_error("The directory's answer is not a server list.");}
#ifndef MUTANT_PUBLIST_FORMAT
    if(!v.isObject()||!v.get("format").isInt()||v.get("format").integer()!=1)throw std::runtime_error("The directory's list has another format. Update the launcher.");
#endif
    if(!v.get("servers").isArray()||!v.get("time").isInt())throw std::runtime_error("The directory's answer is not a server list.");
#ifndef MUTANT_PUBLIST_ROWS
    if(v.get("servers").items().size()>MaxRows)throw std::runtime_error("The directory's list has more servers than a directory keeps.");
#endif
    List out;out.time=v.get("time").integer();out.total=v.get("servers").items().size();
    std::set<std::string> ids,places;
    for(auto& item:v.get("servers").items()) {
        Server s;
        if(!row(item,options,s)){++out.refused;continue;}
#ifndef MUTANT_PUBLIST_EXPIRED
        if(s.expiresAt<=out.time){++out.expired;continue;}
#endif
        auto place=s.address+":"+std::to_string(s.port)+"/"+s.prefix;
#ifndef MUTANT_PUBLIST_DUPLICATE
        if(ids.count(s.id)||places.count(place)){++out.expired;continue;}
#endif
        ids.insert(s.id);places.insert(place);
        out.servers.push_back(std::move(s));
    }
    return out;
}

List fetchList(const Fetch& fetch,const std::string& setting,const Options& options) {
    std::string why;
    auto directory=directoryAddress(setting,why);
    if(directory.empty())throw std::runtime_error(why+" Set the directory address under Settings, or in launcher.ini as directory=https://HOST.");
    int status=0;std::string body;
    if(!fetch(listUrl(directory),MaxBytes,status,body))throw std::runtime_error("The directory did not answer. Check the address and your connection.");
    if(status!=200)throw std::runtime_error("The directory answered "+std::to_string(status)+" instead of its list. Check the address.");
    return parseList(body,options);
}

Probe policyProbe(unsigned timeoutMs) {
    return [timeoutMs](const Server& s,std::string& id){
        strand::Target t;t.address=s.address;t.port=s.port;t.prefix=s.prefix;
        auto send=strand::transport(t,timeoutMs,2*timeoutMs,64*1024);
        strand::Http h;
        if(!strand::call(t,send,"GET",strand::base(t)+api::Policy,"",h)||h.status!=200)return false;
        try{id=strand::parsePolicy(h.body).server;}catch(const std::exception&){return false;}
        return true;};
}
void ping(Server& s,const Probe& probe,const Clock& clock) {
    s.reached=false;s.pingMs=-1;
    std::string answered;
    auto start=clock();
    bool ok=probe(s,answered);
    auto elapsed=clock()-start;
#ifndef MUTANT_PUBLIST_PING_ID
    if(ok&&answered!=s.id)ok=false;   // an address that answers as another server is not this listing
#endif
    if(!ok)return;
    s.reached=true;
#ifdef MUTANT_PUBLIST_PING_CLOCK
    s.pingMs=0;
#else
    s.pingMs=int(std::max<int64_t>(1,std::min<int64_t>(elapsed,MaxPingMs)));
#endif
}
size_t pingAll(std::vector<Server>& servers,const Probe& probe,const Clock& clock) {
    size_t dropped=0;
    if(servers.size()>MaxPinged){dropped=servers.size()-MaxPinged;servers.resize(MaxPinged);}
    for(auto& s:servers)ping(s,probe,clock);
    return dropped;
}
void order(std::vector<Server>& servers) {
    std::stable_sort(servers.begin(),servers.end(),[](const Server& a,const Server& b){
#ifdef MUTANT_PUBLIST_SORT
        return a.name<b.name;
#else
        if(a.reached!=b.reached)return a.reached;
        if(a.reached&&a.pingMs!=b.pingMs)return a.pingMs<b.pingMs;
        if(a.name!=b.name)return a.name<b.name;
        return a.id<b.id;
#endif
    });
}

std::vector<std::string> regions(const std::vector<Server>& servers) {
    std::vector<std::string> out;
    for(auto& s:servers)out.push_back(s.region);
    std::sort(out.begin(),out.end());
#ifndef MUTANT_PUBLIST_REGIONS
    out.erase(std::unique(out.begin(),out.end()),out.end());
#endif
    if(out.size()>MaxRegions)out.resize(MaxRegions);
    return out;
}
std::string defaultRegion(const std::vector<Server>& ordered,const std::vector<std::string>& list,const std::string& previous) {
    if(list.empty())return {};
    if(std::find(list.begin(),list.end(),previous)!=list.end())return previous;
    for(auto& s:ordered)
#ifdef MUTANT_PUBLIST_REGION_NEAREST
        if(std::find(list.begin(),list.end(),s.region)!=list.end())return s.region;
#else
        if(s.reached&&std::find(list.begin(),list.end(),s.region)!=list.end())return s.region;
#endif
    return list.front();
}

Place parsePlace(const std::string& body,const std::string& region,const std::string& version,const Options& options) {
    const char* bad="The directory's answer is not a placement.";
    if(body.size()>MaxPlaceBytes)throw std::runtime_error(bad);
    json::Value v;
    try{v=json::parseFile(body,MaxPlaceBytes);}catch(const std::exception&){throw std::runtime_error(bad);}
#ifndef MUTANT_PUBLIST_PLACE_FORMAT
    if(!v.isObject()||!v.get("format").isInt()||v.get("format").integer()!=1)throw std::runtime_error("The directory's placement has another format. Update the launcher.");
#endif
    if(!v.isObject()||!v.get("time").isInt()||!v.get("region").isString()||!v.has("server"))throw std::runtime_error(bad);
#ifndef MUTANT_PUBLIST_PLACE_ANSWER
    if(v.get("region").string()!=region)throw std::runtime_error("The directory answered for another region.");
#endif
    Place out;out.time=v.get("time").integer();
    auto& item=v.get("server");
    if(item.isNull())return out;
    Server s;
#ifdef MUTANT_PUBLIST_PLACE_ROW
    if(!item.isObject())throw std::runtime_error(bad);
    s.id=item.get("server_id").string();s.name=item.get("name").string();s.address=item.get("address").string();s.prefix=item.get("prefix").string();
    s.region=item.get("region").string();s.version=item.get("version").string();s.port=unsigned(item.get("port").integer());s.relayPort=unsigned(item.get("relay_port").integer());
    s.players=int(item.get("players").integer());s.capacity=int(item.get("capacity").integer());s.expiresAt=item.get("expires_at").integer();
#else
    if(!row(item,options,s))throw std::runtime_error("The directory placed a server whose listing is not valid. It is not joined.");
#endif
#ifndef MUTANT_PUBLIST_PLACE_EXPIRED
    if(s.expiresAt<=out.time)throw std::runtime_error("The directory placed a server whose listing has expired. Try again.");
#endif
#ifndef MUTANT_PUBLIST_PLACE_REGION
    if(s.region!=region)throw std::runtime_error("The directory placed a server of another region. It is not joined.");
#endif
#ifndef MUTANT_PUBLIST_PLACE_VERSION
    if(s.version!=version)throw std::runtime_error("The directory placed a server that runs another version of OpenStrand. It is not joined.");
#endif
    out.found=true;out.server=std::move(s);
    return out;
}

Server quickPlace(const Fetch& fetch,const Probe& probe,const Clock& clock,const std::string& setting,const std::string& region,const std::string& version,const Options& options) {
    std::string why;
    auto directory=directoryAddress(setting,why);
    if(directory.empty())throw std::runtime_error(why+" Set the directory address under Settings, or in launcher.ini as directory=https://HOST.");
    auto url=placeUrl(directory,region,version);
    int status=0;std::string body;
    if(!fetch(url,MaxPlaceBytes,status,body))throw std::runtime_error("The directory did not answer. Check the address and your connection.");
    if(status!=200)throw std::runtime_error("The directory answered "+std::to_string(status)+" instead of a placement. Check the address.");
    auto place=parsePlace(body,region,version,options);
    if(!place.found)throw std::runtime_error("No server in "+region+" has a free place for this version of OpenStrand. Choose another region or refresh the list.");
#ifndef MUTANT_PUBLIST_PLACE_PING
    ping(place.server,probe,clock);
#endif
    auto reason=cannotJoin(place.server);
    if(!reason.empty())throw std::runtime_error(reason);
    return place.server;
}

std::string rowText(const Server& s) {
    return s.name+" | "+s.region+" | "+std::to_string(s.players)+"/"+std::to_string(s.capacity)+" | "+s.preset+" | "+s.version+" | "+
        (s.reached?std::to_string(s.pingMs)+" ms":std::string("no answer"));
}
namespace { std::optional<Server> testMain; }
bool useMain(const std::string& text){
    std::vector<std::string> v{""};for(char c:text)if(c==':')v.push_back("");else v.back()+=c;
    if(v.size()!=4||!hex(v[3],16)||v[1].empty()||v[1].size()>5||v[1].find_first_not_of("0123456789")!=std::string::npos)return false;
    Server s;s.address=v[0];s.port=s.relayPort=unsigned(std::stoul(v[1]));s.prefix=v[2];s.id=v[3];s.name="Test";s.region="Test";s.preset="public";s.capacity=1;testMain=s;return true;}
Server mainServer(){
    if(testMain)return *testMain;
    Server s;s.id="58ae3eea56e51133";s.name="OpenStrand";s.address="149.28.170.93";s.prefix="public";s.region="Oceania";s.preset="public";s.port=s.relayPort=49100;s.capacity=1;return s;}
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
    if(!s.reached)return "This server did not answer the launcher's ping, so it is not offered. Refresh the list or choose another.";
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
        throw std::runtime_error("This listing is not a public server's. It is not joined.");
    mine.group=Group::Join;
    mine.server=s.address;
    uint32_t key=uint32_t(std::stoul(s.id.substr(0,8),nullptr,16));   // the session number of the game's config: names the listing, grants nothing
    mine.secret=key?key:1;
    mine.listed={true,s.port,s.relayPort,s.prefix};
#ifdef MUTANT_PUBLIST_JOIN_ONLY
    mine.name=s.name.substr(0,32);   // a listing choosing the player's name
#endif
    // The production schema decides. A server that takes keys gives the game its relay token just before the launch, so
    // a prefix that cannot be a relay key (empty, or longer than 32) is checked with a token in place.
    auto check=mine;check.relayToken="checked";config(check);
    return mine;
}
}
