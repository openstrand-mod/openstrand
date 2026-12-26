#include "../core/api.h"
#include "../common/http_client.h"
#include "../common/fileio.h"
#include "strand.h"
#include "advice.h"
#include "../common/characters.h"
#include "../world/collection.h"
#include <ctime>
#include <fstream>
#include "../common/json.h"
#include <cctype>
#include <chrono>
#include <ctime>
#include <sstream>
#ifndef _WIN32
#include <thread>
#endif
namespace launcher::strand {
namespace {
constexpr size_t MaxAnswer=16u*1024*1024;
constexpr size_t MaxSettings=1024;   // a policy's settings at most: a bound on what one answer may hold, far above the rules the server has (64 now)
bool oneOf(const std::string& s,std::initializer_list<const char*> allowed){for(auto a:allowed)if(s==a)return true;return false;}
[[noreturn]] void bad(const char* why){throw std::runtime_error(std::string("policy: ")+why);}
bool plain(const std::string& s){for(unsigned char c:s)if(c<0x20||c==0x7f)return false;return true;}
std::string section(const std::string& server){return "server-"+server;}
std::string trim(const std::string& s){size_t b=0,e=s.size();while(b<e&&(s[b]==' '||s[b]=='\t'||s[b]=='\r'))++b;while(e>b&&(s[e-1]==' '||s[e-1]=='\t'||s[e-1]=='\r'))--e;return s.substr(b,e-b);}
bool passText(const std::string& s){if(s.empty()||s.size()>32)return false;for(unsigned char c:s)if(!std::isalnum(c))return false;return true;}
}
std::string base(const Target& t){return t.prefix.empty()?std::string():"/"+t.prefix;}
bool call(const Target& t,const Transport& send,const std::string& method,const std::string& path,const std::string& body,Http& out){
    Headers h;
    if(t.sign&&t.keys)for(auto& x:world::identity::signRequest(*t.keys,method,path,t.server,body,int64_t(std::time(nullptr))+t.clockOffset,world::identity::newNonce()))h.push_back(x);
    return send(method,path,h,body,out);}
std::string message(const Http& h){try{auto v=json::parseFile(h.body,MaxAnswer);if(v.get("message").isString()&&plain(v.get("message").string()))return v.get("message").string();}catch(const std::exception&){}
    return "the server answered "+std::to_string(h.status);}
std::string account(const Session& s,uint32_t steamAccount){
    auto address=worldAddress(s);
#ifndef MUTANT_STRAND_ACCOUNT
    // Two games on one PC are one Steam account: the address names the player, and that name is his key.
    if(auto at=address.find("/k/");at!=std::string::npos){auto end=address.find('/',at+3);return address.substr(at+3,end-at-3);}
#endif
    return steamAccount?std::to_string(76561197960265728ull+steamAccount):std::string();
}
// Why a call that names the player has no account to name: a no-key server knows a Steam player by the Steam account,
// which the Epic and Xbox copies have none of (the default, a server that knows players by their keys, works with either).
std::string noAccount(const Target& t,bool sentence){
#ifdef MUTANT_STRAND_EPIC_WORDS
    (void)t;std::string text="Your Steam account is not known yet. Start Steam, then try again.";
#else
    std::string text=!t.noSteam.empty()?"This server knows players by their Steam account, and the "+t.noSteam+" copy has none. Join a server that knows players by their keys (the default), or ask its owner to turn that on."
                           :"Your Steam account is not known yet. Start Steam, then try again.";
#endif
    if(!sentence&&!text.empty())text[0]=char(text[0]+32);
    return text;
}
Target target(const Session& s,uint32_t steamAccount){
    Target t;t.address=s.group==Group::Host?"127.0.0.1":s.group==Group::Join?s.server:"127.0.0.1";   // solo: nothing is sent to it
    t.port=worldPort(s);t.prefix=worldPrefix(s);t.account=account(s,steamAccount);t.name=s.name;t.colour=s.colour;t.relayId=s.playerId;t.publishJobs=s.publishJobs;t.playJobs=s.playJobs;return t;
}
std::string Policy::value(const std::string& key) const {for(auto& s:settings)if(s.key==key)return s.value;return {};}
std::string Policy::text() const {
    std::string out="This server's rules ("+preset+" preset; "+std::to_string(players)+" of "+std::to_string(limit)+" players):\r\n";
    for(auto& s:settings)out+="- "+s.text+(s.value==s.preset?"":" (the owner changed this from the preset's "+s.preset+")")+"\r\n";
    out+=keys()?"This server knows players by their keys: your launcher's key is you here, and nobody else can sign in, build or withdraw in your name. The traffic is not encrypted: use a LAN or VPN."
               :"Anyone who has this group's invite can act for any player here: there are no player accounts yet. Join friends' servers only.";
    return out;
}
Policy parsePolicy(const std::string& body){
    json::Value v;
    try{v=json::parseFile(body,MaxAnswer);}catch(const std::exception&){bad("not JSON");}
    Policy p;
    p.hostFinish=v.get("story_finish_host").boolean();
#ifndef MUTANT_STRAND_PARSE
    if(!v.isObject()||v.get("format").integer()!=1||!v.get("format").isInt())bad("not format 1");
    p.server=v.get("server").string();
    // The id names the server's section in launcher.ini: letters and digits only.
    if(p.server.size()<4||p.server.size()>32)bad("bad server id");
    for(char c:p.server)if(!((c>='a'&&c<='z')||(c>='A'&&c<='Z')||(c>='0'&&c<='9')))bad("bad server id");
    p.preset=v.get("preset").string();if(!oneOf(p.preset,{"friends","solo","public"}))bad("unknown preset");
    if(!v.get("players").get("count").isInt()||!v.get("players").get("limit").isInt())bad("no players");
    if(!v.get("settings").isArray()||v.get("settings").items().empty()||v.get("settings").items().size()>MaxSettings)bad("no settings");
#else
    p.server=v.get("server").string();p.preset=v.get("preset").string();
#endif
    if(v.get("name").isString())p.name=v.get("name").string();
    p.players=v.get("players").get("count").integer();p.limit=v.get("players").get("limit").integer();p.time=v.get("time").integer();
    for(auto& s:v.get("settings").items()){
        Setting one{s.get("key").string(),s.get("value").string(),s.get("preset").string(),s.get("text").string()};
#ifndef MUTANT_STRAND_PARSE
        for(const char* k:{"key","value","preset","text"})if(!s.get(k).isString()||!plain(s.get(k).string())||s.get(k).string().size()>400)bad("a setting is not four lines of text");
        if(one.key.empty()||one.text.empty())bad("a setting without a name or words");
#endif
        p.settings.push_back(one);}
#ifndef MUTANT_STRAND_PARSE
    if(!oneOf(p.value("offer_builds"),{"yes","no","ask"})||!oneOf(p.value("offer_old"),{"yes","no"}))bad("no defaults for a player's choices");
#endif
    return p;
}
std::string request(const Target& t,const std::string& method,const std::string& path,const Headers& headers,const std::string& body){
    return common::http::requestText(method,path,t.address+":"+std::to_string(t.port),headers,body);
}
bool parseResponse(const std::string& raw,Http& out){
    common::http::Response r;if(!common::http::parseResponse(raw,MaxAnswer,r))return false;
    out.status=r.status;out.body=std::move(r.body);return true;
}
Transport transport(const Target& t,unsigned ms,unsigned totalMs,size_t maxBytes){
    return [t,ms,totalMs,maxBytes](const std::string& method,const std::string& path,const Headers& headers,const std::string& body,Http& out){
        auto ip=mod::peerAddress(t.address);if(!ip||!t.port||t.port>65535)return false;
        common::http::ClientLimits limits;limits.connectMs=ms;
        // `totalMs` bounds the whole exchange (connect included). 0 used to mean "no bound, each wait at most `ms`"; the
        // shared client has one deadline, so 0 is now ten waits (at least 10 s): room for the largest answer a trusted
        // server sends (a 512 KB story-save chunk) on a slow link, and a server that takes the connection and then says
        // nothing costs the caller seconds, not minutes.
        limits.totalMs=totalMs?totalMs:std::max(10u*ms,10000u);
#ifdef MUTANT_PUBLIST_PING_DEADLINE
        limits.totalMs=10u*60u*1000u;   // no deadline worth the name: a server that drips holds the ping
#endif
        limits.maxBody=maxBytes?maxBytes:MaxAnswer;
        common::http::Response r;
        if(!common::http::exchange(*ip,t.port,request(t,method,path,headers,body),limits,r))return false;
        out.status=r.status;out.body=std::move(r.body);return true;};
}
const char* fetchText(Fetch f){
    switch(f){
    case Fetch::Ok:return "The server showed its rules.";
    case Fetch::Old:return "This server does not show its rules (an OpenStrand server from before the launcher could ask). It shares what every player builds with every player, and has no choices for you.";
    case Fetch::WrongKey:return "The server does not know this group's key. Ask the host for a new invite. Your game was not started.";
    case Fetch::Unreachable:return "The group's server did not answer. Ask the host to start it, check the invite and the host's Windows Firewall, then try again. Your game was not started.";
    default:return "The group's server answered in a form this launcher cannot read (another version?). Your game was not started.";
    }
}
Fetch fetchPolicy(const Target& t,const Transport& send,Policy& p,std::string* raw){
    Http h;if(!call(t,send,"GET",base(t)+api::Policy,"",h))return Fetch::Unreachable;
    if(h.status==404){
        // No launcher API here. A gateway call without a session tells an older server (401: the key is right) from a
        // server that does not know the key (404).
        Http g;if(!send("GET",base(t)+"/gate/e/getVersion",{},"",g))return Fetch::Unreachable;
#ifndef MUTANT_STRAND_WRONG_KEY
        return g.status==401?Fetch::Old:Fetch::WrongKey;
#else
        return Fetch::Old;
#endif
    }
    if(h.status!=200)return Fetch::Bad;
    try{p=parsePolicy(h.body);}catch(const std::exception&){return Fetch::Bad;}
    if(raw)*raw=h.body;
    return Fetch::Ok;
}
bool identify(Target& t,const Policy& p,int64_t localNow,std::string& why){
    if(!p.keys())return true;
    if(!t.keys){why="This server knows players by their keys, and this launcher has none.";return false;}
    t.account=world::identity::account(t.keys->pub);t.server=p.server;t.clockOffset=p.time?p.time-localNow:0;
#ifndef MUTANT_STRAND_SIGN
    t.sign=true;
#endif
    return true;
}
bool takePasses(const Target& t,const Transport& send,Passes& out,std::string& why){
    if(!t.sign||!t.keys){why="this launcher has no key for the server.";return false;}
    json::Value body=json::Value::object();body.set("player",t.account);
    // The ticket names the player as the launcher shows him: other players see this name, not his Steam name.
    json::Value named=body;if(!t.name.empty())named.set("name",t.name);
    Http a,b;
    if(!call(t,send,"POST",base(t)+api::Ticket,named.dump(),a)||!call(t,send,"POST",base(t)+api::RelayToken,body.dump(),b)){why="the server did not answer.";return false;}
    if(a.status!=200){why=message(a)+".";return false;}
    if(b.status!=200){why=message(b)+".";return false;}
    try{
        auto ta=json::parseFile(a.body,MaxAnswer),tb=json::parseFile(b.body,MaxAnswer);
        Passes p{ta.get("ticket").string(),tb.get("token").string(),uint64_t(tb.get("relay_id").integer()),{}, {}};
        // The relay id is made from the key: a server that names another one is not the server this key talks to.
        if(!passText(p.ticket)||!passText(p.relayToken)||p.relayId!=world::identity::relayId(t.keys->pub))throw std::runtime_error("bad passes");
        out=p;
    }catch(const std::exception&){why="its answer cannot be read.";return false;}
    return true;
}
void usePasses(Session& s,const Passes& p){s.signInTicket=p.ticket;s.relayToken=p.relayToken;s.playerId=p.relayId;}
void useNoticeToken(Session& s,const Passes& p){s.noticeToken=p.noticeToken;}
void useJobToken(Session& s,const Passes& p){s.jobToken=(s.publishJobs||s.playJobs||s.openPlay)?p.jobToken:std::string();}
void usePolicy(Session& s,const Policy& p){
    // The host's play style (advice.h): a joiner's game uses it for this session; the joiner's saved choices stay. The host's own
    // game uses the host's choices, whatever an earlier start told the server.
#ifndef MUTANT_STRAND_PLAY_STYLE
    if(s.group==Group::Join)
#endif
    {auto f=advice::follow(p.value("play_style"),advice::Set{s.choices,s.quickChat});s.choices=f.choices;s.quickChat=f.quickChat;}
    // The server's rule `characters` (common/characters.h) goes to the game as written by the server's own grammar; `all` is the mod's
    // default and so nothing is written. A word this launcher cannot read is left out: the game then follows its own default.
    s.serverCharacters.clear();
#ifndef MUTANT_PLAYFLOW_CHARACTERS_DROPPED
    {characters::Rule r;std::string why;
     if(characters::parseRule(p.value("characters"),r,why)&&r.kind!=characters::Rule::Kind::All)s.serverCharacters=characters::formatRule(r);}
#endif
    s.serverPowers=p.value("powers")=="on";
    s.openPlay=p.value("open_play")=="on";s.openPublish=s.openPlay&&p.value("jobs")=="everyone";
    s.jobRulesServer=p.server;s.jobActions=p.value("job_actions");s.jobSaves=p.value("job_saves")=="on";
    s.jobFallback=p.value("job_fallback")=="on";s.jobBoard=p.value("job_board")=="on";s.jobHostile=p.value("hostile")=="on";s.jobHostileDamage=p.value("hostile_damage").empty()?"stamina":p.value("hostile_damage");
#ifndef MUTANT_STRAND_TEST_MODE
    s.serverTestMode=p.value("test_mode")=="on";
#else
    s.serverTestMode=!p.settings.empty();
#endif
#ifndef MUTANT_STRAND_SERVER_WORLD
    s.serverWorld=p.value("world")=="server"?p.server:std::string();
#else
    s.serverWorld.clear();
#endif
#ifndef MUTANT_STRAND_FREE_BUILD
    s.serverFreeBuild=p.value("free_build")=="on";
#else
    s.serverFreeBuild=!p.settings.empty();
#endif
#ifndef MUTANT_STRAND_VOICE
    s.serverVoice=p.value("voice")=="on";
#else
    s.serverVoice=!p.settings.empty();
#endif
}
bool takeNoticeToken(const Target& t,const Transport& send,std::string& token,std::string& why){
    token.clear();
    if(t.account.empty()){why="your account on the server is not known.";return false;}
    json::Value body=json::Value::object();body.set("player",t.account);
#ifndef MUTANT_COLOURS_LAUNCHER
    body.set("colour",t.colour);if(!t.sign&&t.relayId)body.set("relay_id",std::to_string(t.relayId));
#endif
    // With the player's name, which a server without player keys has from nowhere else; an earlier server refuses the field.
    json::Value named=body;if(!t.name.empty())named.set("name",t.name);
    Http h;bool said=call(t,send,"POST",base(t)+api::NoticeToken,named.dump(),h);
#ifndef MUTANT_STRAND_NAME_OLD
    if(said&&h.status==400&&!t.name.empty()){h=Http{};said=call(t,send,"POST",base(t)+api::NoticeToken,body.dump(),h);}
#endif
    if(!said){why="the server did not answer.";return false;}
    if(h.status!=200){why=message(h)+".";return false;}
    try{auto v=json::parseFile(h.body,MaxAnswer);if(!passText(v.get("token").string()))throw std::runtime_error("bad token");token=v.get("token").string();}
    catch(const std::exception&){why="its answer cannot be read.";return false;}
    return true;
}
bool takeJobToken(const Target& t,const Transport& send,std::string& token,std::string& why){
    token.clear();
#ifndef MUTANT_JOB_TOKEN_FETCH_OPTIN
    if(!t.publishJobs&&!t.playJobs)return true;
#endif
    if(t.account.empty()){why="Your account on the server is not known.";return false;}
    json::Value body=json::Value::object();body.set("player",t.account);body.set("publish",t.publishJobs);
    Http h;
    if(!call(t,send,"POST",base(t)+api::JobToken,body.dump(),h)){
        why="The server did not answer the job credential request.";return false;}
    // Never include the response body in an error: it can contain the credential.
    if(h.status!=200){why="The server refused the job credential (HTTP "+std::to_string(h.status)+").";return false;}
    try{auto v=json::parseFile(h.body,MaxAnswer);
        if(!passText(v.get("token").string()))throw std::runtime_error("bad job token");
#ifndef MUTANT_JOB_TOKEN_SCOPE
        if(v.get("publish").kind()!=json::Value::Bool||v.get("publish").boolean()!=t.publishJobs)throw std::runtime_error("wrong job token scope");
#endif
        token=v.get("token").string();
    }catch(const std::exception&){why="The server's job credential cannot be read.";return false;}
    return true;
}
bool openJobToken(Target& t,const Transport& send,const Policy& rules,std::string& token,std::string& why){
#ifndef MUTANT_JOB_TOKEN_OPEN_HOST
    if(rules.value("open_play")=="on"){t.playJobs=true;t.publishJobs=t.publishJobs||rules.value("jobs")=="everyone";}
#endif
    return takeJobToken(t,send,token,why);
}
static bool hostPassesAs(Target& t,const Transport& send,unsigned tries,Passes& out,bool& keyed,std::string& why,Policy* read,Fetch& how){
    out=Passes{};
    Policy p;Fetch f=Fetch::Unreachable;
    for(unsigned i=0;i<std::max(1u,tries);++i){
        if(i){
#ifdef _WIN32
            Sleep(500);   // the launcher's MinGW has no std::thread
#else
            std::this_thread::sleep_for(std::chrono::milliseconds(500));
#endif
        }
        f=fetchPolicy(t,send,p);if(f!=Fetch::Unreachable)break;}
    keyed=false;how=f;
    if(f==Fetch::Ok&&read)*read=p;
    if(f==Fetch::Old){if(t.publishJobs){why="This server does not support job publishing.";return false;}return true;}
    if(f!=Fetch::Ok){why=fetchText(f);return false;}
    if(!identify(t,p,int64_t(std::time(nullptr)),why))return false;
    keyed=p.keys();
    if(keyed&&!takePasses(t,send,out,why)){why="The group server gave your game no sign-in ticket: "+why;return false;}
    std::string none;takeNoticeToken(t,send,out.noticeToken,none);   // none: the game starts without strand notices
    if(!takeJobToken(t,send,out.jobToken,why))return false;
    return true;
}
bool hostPasses(Target& t,const Transport& send,unsigned tries,Passes& out,bool& keyed,std::string& why,Policy* read){
    Fetch how;return hostPassesAs(t,send,tries,out,keyed,why,read,how);
}
bool hostPassesOwn(Target& t,const Transport& send,unsigned tries,Passes& out,bool& keyed,std::string& why,Policy* read,const std::function<bool()>& replace){
    Fetch how;if(hostPassesAs(t,send,tries,out,keyed,why,read,how))return true;
    if(how!=Fetch::WrongKey)return false;
#ifndef MUTANT_STRAND_HOST_STALE
    // The server answering does not know the key this launcher just made its server with: a server of an earlier start
    // keeps the port (a second one cannot take it and leaves). It is the host's own, so it is replaced, not reported.
    if(replace&&replace()&&hostPassesAs(t,send,tries,out,keyed,why,read,how))return true;
#else
    (void)replace;
#endif
    if(how==Fetch::WrongKey)why="Something else is answering on this group's server port and does not know this group's key (an OpenStrand server from another folder, or another program). Close it, or pick another port in Settings, then try again. Your game was not started.";
    return false;
}
bool validChoices(const Choices& c){return oneOf(c.offerBuilds,{"yes","no","ask"})&&oneOf(c.offerOld,{"yes","no"});}
Choices defaults(const Policy& p){
#ifndef MUTANT_STRAND_DEFAULTS
    return {p.value("offer_builds"),p.value("offer_old")};
#else
    (void)p;return {"yes","no"};
#endif
}
std::string choicesText(const Choices& c){
    return std::string(c.offerBuilds=="yes"?"what you build here is shared":c.offerBuilds=="no"?"what you build here is kept for you":"what you build here waits for your answer")
           +"; "+(c.offerOld=="yes"?"your older strand may be offered":"your older strand is not offered");
}
std::string iniGet(const std::string& ini,const std::string& name,const std::string& key){
    std::istringstream in(ini);std::string row;bool inside=false;
    while(std::getline(in,row)){
        row=trim(row);
        if(!row.empty()&&row[0]=='['){inside=row=="["+name+"]";continue;}
#ifdef MUTANT_STRAND_PER_SERVER
        inside=true;
#endif
        auto eq=row.find('=');if(inside&&eq!=std::string::npos&&trim(row.substr(0,eq))==key)return trim(row.substr(eq+1));}
    return {};
}
std::string iniSet(const std::string& ini,const std::string& name,const std::string& key,const std::string& value){
    if(value.find_first_of("\r\n")!=std::string::npos||key.find_first_of("\r\n=[]")!=std::string::npos||name.find_first_of("\r\n[]")!=std::string::npos)throw std::runtime_error("A setting with a line break.");
    std::vector<std::string> rows;{std::istringstream in(ini);std::string row;while(std::getline(in,row)){if(!row.empty()&&row.back()=='\r')row.pop_back();rows.push_back(row);}}
    long header=-1,lastRow=-1;bool inside=false;
    for(size_t i=0;i<rows.size();++i){
        auto row=trim(rows[i]);
        if(!row.empty()&&row[0]=='['){inside=row=="["+name+"]";if(inside)header=lastRow=long(i);continue;}
        if(!inside)continue;
        if(!row.empty())lastRow=long(i);
        auto eq=row.find('=');
        if(eq!=std::string::npos&&trim(row.substr(0,eq))==key){rows[i]=key+"="+value;header=-2;break;}}
    if(header==-1){if(!rows.empty()&&!trim(rows.back()).empty())rows.push_back("");rows.push_back("["+name+"]");rows.push_back(key+"="+value);}
    else if(header>=0)rows.insert(rows.begin()+lastRow+1,key+"="+value);   // after the section's last setting
    std::string out;for(auto& r:rows)out+=r+"\n";return out;
}
Choices remembered(const std::string& ini,const Policy& p){
    Choices c=defaults(p),kept{iniGet(ini,section(p.server),"offer_builds"),iniGet(ini,section(p.server),"offer_old")};
    if(oneOf(kept.offerBuilds,{"yes","no","ask"}))c.offerBuilds=kept.offerBuilds;
    if(oneOf(kept.offerOld,{"yes","no"}))c.offerOld=kept.offerOld;
    return c;
}
std::string remember(const std::string& ini,const std::string& server,const Choices& c){
    return iniSet(iniSet(ini,section(server),"offer_builds",c.offerBuilds),section(server),"offer_old",c.offerOld);
}
bool sendChoices(const Target& t,const Transport& send,const Choices& c,std::string& why){
    if(t.account.empty()){why=noAccount(t,false);return false;}
    if(!validChoices(c)){why="these are not choices this server takes.";return false;}
    json::Value body=json::Value::object();body.set("player",t.account);body.set("offer_builds",c.offerBuilds);body.set("offer_old",c.offerOld);
    Http h;if(!call(t,send,"POST",base(t)+api::Choices,body.dump(),h)){why="the server did not answer.";return false;}
    if(h.status!=200){why=message(h)+".";return false;}
    return true;
}
Join join(const Target& given0,const Transport& send,const std::string& ini,const Choices& given,bool game){
    Join j;j.ini=ini;j.target=given0;Target& t=j.target;j.fetched=fetchPolicy(t,send,j.policy,&j.raw);
    if(j.fetched==Fetch::Old){
        if(t.publishJobs&&game){j.message="This server does not support job publishing. Your game was not started.";return j;}
#ifndef MUTANT_STRAND_OLD_SERVER
        j.start=true;
#endif
        j.message=fetchText(j.fetched);return j;}
    if(j.fetched!=Fetch::Ok){j.message=fetchText(j.fetched);return j;}
    {std::string why;if(!identify(t,j.policy,int64_t(std::time(nullptr)),why)){j.message=why+" Your game was not started.";return j;}}
    j.keyed=j.policy.keys();
    j.choices=remembered(ini,j.policy);
    if(!given.offerBuilds.empty())j.choices.offerBuilds=given.offerBuilds;
    if(!given.offerOld.empty())j.choices.offerOld=given.offerOld;
    if(!validChoices(j.choices)){j.message="Share what I build: yes, no or ask; older strand: yes or no. Your game was not started.";return j;}
    j.ini=remember(ini,j.policy.server,j.choices);
    std::string why;
    if(!sendChoices(t,send,j.choices,why)){
        j.message="The server did not take your choices: "+why+" Your game was not started.";
#ifdef MUTANT_STRAND_SEND_FAIL
        j.start=true;
#endif
        return j;}
    if(j.keyed&&game&&!takePasses(t,send,j.passes,why)){
        j.message="The server gave your game no sign-in ticket: "+why+" Your game was not started.";
#ifdef MUTANT_STRAND_NO_PASSES
        j.start=true;
#endif
        return j;}
    // What the game is told about his builds here: a notice token for its mod. Without one the game starts all the same.
    if(game&&!takeNoticeToken(t,send,j.passes.noticeToken,why)){
#ifdef MUTANT_STRAND_NOTICE_FATAL
        j.message="The server gave your game no notice token: "+why;return j;
#endif
    }
    // On a server with something to play for everyone (open_play) the token comes without a setting. A refusal then costs the job finder, not the start.
    const bool asked=t.publishJobs||t.playJobs;
    if(game&&!openJobToken(t,send,j.policy,j.passes.jobToken,why)){if(asked){j.message=why+" Your game was not started.";return j;}j.passes.jobToken.clear();}
    j.start=true;j.message="Your choices for this server: "+choicesText(j.choices)+".";
    return j;
}
std::string Me::text() const {
    if(!known)return "You have not played on this server yet.";
    return "Here you have: "+std::to_string(shared)+" shared, "+std::to_string(waitingYou)+" waiting for your answer, "+std::to_string(waitingOwner)+" waiting for the owner, "
           +std::to_string(held)+" held by the server's rules, "+std::to_string(kept)+" kept for you, "+std::to_string(remnants)+" remnants; "+std::to_string(likes)+" likes."
           +(member?" You are a member.":"");
}
std::string Object::text() const {
    std::string s=kind+"  area "+std::to_string(area)+"  ";
    s+=state=="waiting"?(waitingFor=="owner"?"waits for the owner":"waits for your answer"):state=="held"?"held: "+held+(waitingFor=="you"?" (then your answer)":""):state=="kept"?"kept for you":state=="remnant"?"remnant (nobody's now)":state;
    return s+"  "+std::to_string(likes)+(likes==1?" like":" likes")+"  ("+id+")";
}
bool fetchMe(const Target& t,const Transport& send,Me& me,std::string& why){
    if(t.account.empty()){why=noAccount(t);return false;}
    Http h;if(!call(t,send,"GET",base(t)+api::Me+std::string("?player=")+t.account,"",h)){why=fetchText(Fetch::Unreachable);return false;}
    if(h.status!=200){why=message(h);return false;}
    try{
        auto v=json::parseFile(h.body,MaxAnswer);if(!v.isObject())throw std::runtime_error("not an object");
        me=Me();me.known=v.get("known").boolean();me.member=v.get("member").boolean();me.id=v.get("player").string();
        me.offerBuilds=v.get("choices").get("offer_builds").string();me.offerOld=v.get("choices").get("offer_old").string();
        me.shared=v.get("shared").integer();me.waitingYou=v.get("waiting_you").integer();me.waitingOwner=v.get("waiting_owner").integer();
        for(auto& m:v.get("held").members())me.held+=m.second.integer();
        me.kept=v.get("kept").integer();me.remnants=v.get("remnants").integer();me.likes=v.get("likes").integer();
    }catch(const std::exception&){why=fetchText(Fetch::Bad);return false;}
    return true;
}
bool fetchMine(const Target& t,const Transport& send,std::vector<Object>& list,std::string& why){
    if(t.account.empty()){why=noAccount(t);return false;}
    Http h;if(!call(t,send,"GET",base(t)+api::Mine+std::string("?player=")+t.account,"",h)){why=fetchText(Fetch::Unreachable);return false;}
    if(h.status==404){why="This server has no list of your objects (an OpenStrand server from before the launcher could ask).";return false;}
    if(h.status!=200){why=message(h);return false;}
    try{
        auto v=json::parseFile(h.body,MaxAnswer);if(!v.get("objects").isArray())throw std::runtime_error("no list");
        list.clear();
        for(auto& o:v.get("objects").items()){
            Object x;x.id=o.get("id").string();x.kind=o.get("kind").string();x.state=o.get("state").string();x.waitingFor=o.get("waiting_for").string();
            x.held=o.get("held_text").string();x.area=o.get("area").integer();x.likes=o.get("likes").integer();
            if(x.id.empty()||!plain(x.id+x.kind+x.state+x.held))throw std::runtime_error("bad object");
            list.push_back(x);}
    }catch(const std::exception&){why=fetchText(Fetch::Bad);return false;}
    return true;
}
std::string Friend::text() const {
    return (name.empty()?std::string("(not seen here yet)"):name)+"  "+(shortKey.empty()?key:shortKey);}
std::string shortKeyText(const std::string& typed){
    std::string hex;
    for(char c:typed){if(c==' '||c=='-')continue;if(!std::isxdigit(static_cast<unsigned char>(c)))return "";hex+=char(std::tolower(static_cast<unsigned char>(c)));}
    if(hex.size()!=16)return "";
    return hex.substr(0,4)+" "+hex.substr(4,4)+" "+hex.substr(8,4)+" "+hex.substr(12,4);}
namespace {
bool readFriends(const std::string& body,Friends& out){
    try{
        auto v=json::parseFile(body,MaxAnswer);if(!v.get("friends").isArray())return false;
        Friends f;f.show=v.get("show_others").string();
#ifndef MUTANT_STRAND_FRIENDS_READ
        if(f.show!=""&&f.show!="everyone"&&f.show!="friends"&&f.show!="nobody")return false;   // shown as it is: only a choice
#endif
        for(auto& x:v.get("friends").items()){
            Friend g;g.key=x.get("key").string();g.shortKey=x.get("short").string();g.name=x.get("name").string();g.known=x.get("known").boolean();
            if(g.key.empty()||!plain(g.key+g.shortKey+g.name))return false;
            f.list.push_back(g);}
        out=std::move(f);return true;
    }catch(const std::exception&){return false;}
}
}
bool fetchFriends(const Target& t,const Transport& send,Friends& out,std::string& why){
    if(t.account.empty()){why=noAccount(t);return false;}
    Http h;if(!call(t,send,"GET",base(t)+api::Friends+std::string("?player=")+t.account,"",h)){why=fetchText(Fetch::Unreachable);return false;}
    if(h.status==404){why="This server has no friend lists (an OpenStrand server from before them).";return false;}
    if(h.status!=200){why=message(h);return false;}
    if(!readFriends(h.body,out)){why=fetchText(Fetch::Bad);return false;}
    return true;
}
bool changeFriends(const Target& t,const Transport& send,const std::vector<std::string>& add,const std::vector<std::string>& remove,const std::string& show,Friends& out,std::string& why){
    if(t.account.empty()){why=noAccount(t);return false;}
    json::Value body=json::Value::object();body.set("player",t.account);
    if(!add.empty()){json::Value a=json::Value::array();for(auto& x:add)a.push(x);body.set("add",a);}
    if(!remove.empty()){json::Value r=json::Value::array();for(auto& x:remove)r.push(x);body.set("remove",r);}
    if(!show.empty())body.set("show_others",show);
    Http h;if(!call(t,send,"POST",base(t)+api::Friends,body.dump(),h)){why=fetchText(Fetch::Unreachable);return false;}
    if(h.status==404){why="This server has no friend lists (an OpenStrand server from before them).";return false;}
    if(h.status!=200){why=message(h);return false;}
    if(!readFriends(h.body,out)){why=fetchText(Fetch::Bad);return false;}
    return true;
}
bool act(const Target& t,const Transport& send,const std::string& call,const std::string& object,std::string& result){
    if(call!="offer"&&call!="withdraw")throw std::runtime_error("offer or withdraw");
    if(t.account.empty()){result=noAccount(t);return false;}
    json::Value body=json::Value::object();body.set("player",t.account);
    if(object.empty())body.set("all",true);else body.set("object",object);
    Http h;if(!strand::call(t,send,"POST",base(t)+std::string(api::Coop)+call,body.dump(),h)){result=fetchText(Fetch::Unreachable);return false;}
    if(h.status!=200){result="Refused: "+message(h)+".";return false;}
    try{
        auto v=json::parseFile(h.body,MaxAnswer);
        result=call=="offer"?"Offered: "+std::to_string(v.get("offered").integer())+"."
                            :"Withdrawn: "+std::to_string(v.get("removed").integer())+" removed, "+std::to_string(v.get("remnants").integer())+" stay as remnants.";
    }catch(const std::exception&){result=fetchText(Fetch::Bad);return false;}
    return true;
}
// ---- Collections (../docs/COLLECTIONS.md) -------------------------------------------------------------------------
std::string Made::message() const {
    std::string m="A collection of "+description+".";
    if(!leftOut.empty())m+=" Left out: "+std::to_string(leftOut.size())+" ("+leftOut.front()+(leftOut.size()>1?", ...":"")+").";
    return m;}
std::string Imported::message() const {
    std::string m="Imported "+std::to_string(imported)+" structures ("+description+")";
    if(imported)m+=": "+std::to_string(shared)+" shared, "+std::to_string(held)+" held for you, "+std::to_string(kept)+" kept for you, "+std::to_string(waiting)+" waiting";
    m+=".";
    if(!leftOut.empty())m+=" Left out: "+std::to_string(leftOut.size())+" ("+leftOut.front()+(leftOut.size()>1?", ...":"")+").";
    if(imported)m+=" Your game is handed them when it loads that area (with \"Build other players' structures\" on).";
    return m;}
bool makeCollection(const Target& t,const Transport& send,const std::vector<std::string>& objects,int64_t nearMetres,const std::string& name,uint64_t relayId,Made& out,std::string& why){
    if(t.account.empty()){why=noAccount(t);return false;}
    if(objects.empty()==(nearMetres<=0)){why="Select rows, or give a distance in metres.";return false;}
    if(!name.empty()&&!collection::nameText(name)){why="A collection's name is 1 to 32 bytes of text without a space at either end.";return false;}
    json::Value body=json::Value::object();body.set("player",t.account);
    if(!objects.empty()){json::Value list=json::Value::array();for(auto& o:objects)list.push(o);body.set("objects",list);}
    else body.set("near",nearMetres);
    if(!name.empty())body.set("name",name);
    if(!t.sign&&relayId)body.set("relay_id",std::to_string(relayId));
    Http h;if(!call(t,send,"POST",base(t)+api::Collection,body.dump(),h)){why=fetchText(Fetch::Unreachable);return false;}
    if(h.status==404&&h.body.find("not found")!=std::string::npos){why="This server makes no collections (an OpenStrand server from before them).";return false;}
    if(h.status!=200){why="Refused: "+message(h)+".";return false;}
    try{
        auto v=json::parseFile(h.body,MaxAnswer);Made m;m.text=v.get("collection").string();m.count=v.get("count").integer();
        collection::Collection c;std::string bad;if(!collection::parse(m.text,c,bad)||int64_t(c.items.size())!=m.count)throw std::runtime_error("bad collection");
        m.description=collection::describe(c);
        for(auto& l:v.get("left_out").items())m.leftOut.push_back(l.get("id").string()+": "+l.get("why").string());
        out=m;return true;
    }catch(const std::exception&){why=fetchText(Fetch::Bad);return false;}
}
bool importCollection(const Target& t,const Transport& send,const std::string& text,const std::string& place,uint64_t relayId,Imported& out,std::string& why){
    if(t.account.empty()){why=noAccount(t);return false;}
    if(place!="here"&&place!="original"){why="Choose Here or Original place.";return false;}
    std::string checked,description;if(!readCollection(text,checked,description,why))return false;
    json::Value body=json::Value::object();body.set("player",t.account);body.set("collection",checked);body.set("place",place);
    if(!t.sign&&relayId)body.set("relay_id",std::to_string(relayId));
    Http h;if(!call(t,send,"POST",base(t)+api::Import,body.dump(),h)){why=fetchText(Fetch::Unreachable);return false;}
    if(h.status==404&&h.body.find("not found")!=std::string::npos){why="This server takes no collections (an OpenStrand server from before them).";return false;}
    if(h.status!=200){why="Refused: "+message(h)+".";return false;}
    try{
        auto v=json::parseFile(h.body,MaxAnswer);Imported m;
        m.imported=v.get("imported").integer();m.shared=v.get("shared").integer();m.held=v.get("held").integer();m.kept=v.get("kept").integer();m.waiting=v.get("waiting").integer();
        m.source=v.get("source").string();m.description=description;
        if(!v.get("ids").isArray()||int64_t(v.get("ids").items().size())!=m.imported)throw std::runtime_error("bad answer");
        for(auto& l:v.get("left_out").items())m.leftOut.push_back("structure "+std::to_string(l.get("index").integer()+1)+": "+l.get("why").string());
        out=m;return true;
    }catch(const std::exception&){why=fetchText(Fetch::Bad);return false;}
}
bool readCollection(const std::string& pasted,std::string& text,std::string& description,std::string& why){
    if(pasted.size()>4*collection::MaxTextChars){why="That is too long to be a collection.";return false;}
    std::string found=collection::find(pasted);
    if(found.empty()){why="There is no collection in that text: a collection begins with DSK1-.";return false;}
    collection::Collection c;std::string bad;
#ifndef MUTANT_LAUNCHER_COLLECTION_UNCHECKED
    if(!collection::parse(found,c,bad)){why="That collection cannot be read: "+bad+".";return false;}
#endif
    text=found;description=collection::describe(c);return true;}
std::string collectionFileName(const std::string& name,int64_t utc){
    std::string base;
    for(char ch:name){if((ch>='a'&&ch<='z')||(ch>='A'&&ch<='Z')||(ch>='0'&&ch<='9')||ch=='-'||ch=='_')base+=ch;else if(ch==' '&&!base.empty()&&base.back()!='-')base+='-';}
    while(!base.empty()&&base.back()=='-')base.pop_back();
    if(base.empty())base="collection";
    if(base.size()>32)base.resize(32);
    std::time_t t=std::time_t(utc);std::tm tm{};
#ifdef _WIN32
    gmtime_s(&tm,&t);
#else
    gmtime_r(&t,&tm);
#endif
    char stamp[32];std::strftime(stamp,sizeof stamp,"%Y%m%d-%H%M%S",&tm);
    return base+"-"+stamp+".dsk";}
std::string saveCollection(const std::filesystem::path& folder,const std::string& text,const std::string& name,int64_t utc,std::string& why){
    std::string checked,description;if(!readCollection(text,checked,description,why))return {};
    try{
        std::filesystem::create_directories(folder);
        auto file=folder/collectionFileName(name,utc);
        for(int n=2;std::filesystem::exists(file)&&n<100;++n)file=folder/(collectionFileName(name,utc).substr(0,collectionFileName(name,utc).size()-4)+"-"+std::to_string(n)+".dsk");
        common::replaceFileOrThrow(file,checked+"\r\n");
        return file.string();
    }catch(const std::exception&){why="Cannot write the collection file in "+folder.string()+".";return {};}
}
bool loadCollection(const std::filesystem::path& file,std::string& text,std::string& description,std::string& why){
    std::error_code e;auto size=std::filesystem::file_size(file,e);
    if(e){why="Cannot read "+file.string()+".";return false;}
    if(size>size_t(4*collection::MaxTextChars)){why="That file is too big to be a collection.";return false;}
    std::ifstream f(file,std::ios::binary);std::string all((std::istreambuf_iterator<char>(f)),{});
    if(!f&&!f.eof()){why="Cannot read "+file.string()+".";return false;}
    return readCollection(all,text,description,why);}
}
