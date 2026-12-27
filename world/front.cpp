#include "front.h"
#include "../core/api.h"
#include "api.h"
#include "dashboard.h"
#include "dashboard_editor.h"
#include <cctype>
namespace world {
namespace {
Reply notFound(){return Reply{404,"{\"status\":\"404\",\"code\":404,\"message\":\"not found\"}"};}
Reply rateLimited(){return Reply{429,"{\"message\":\"player request rate exceeded\"}"};}
int hexValue(char c){return c>='0'&&c<='9'?c-'0':c>='a'&&c<='f'?c-'a'+10:c>='A'&&c<='F'?c-'A'+10:-1;}
std::string query(const std::string& q,const std::string& name){
    size_t at=0;
    while(at<q.size()){
        size_t end=q.find('&',at);if(end==std::string::npos)end=q.size();
        size_t eq=q.find('=',at);
        if(eq!=std::string::npos&&eq<end&&q.compare(at,eq-at,name)==0){
            std::string out;
            for(size_t i=eq+1;i<end;++i){
                if(q[i]=='%'&&i+2<end&&hexValue(q[i+1])>=0&&hexValue(q[i+2])>=0){out+=char(hexValue(q[i+1])*16+hexValue(q[i+2]));i+=2;}
                else out+=q[i]=='+'?' ':q[i];}
            return out;}
        at=end+1;}
    return {};
}
}
std::string steamIdOf(const std::string& hex){
    // Ticket layout: a 4-byte length (20), an 8-byte token, then the 8-byte Steam id, little-endian.
    if(hex.size()<40)return {};
    uint64_t id=0;
    for(int i=0;i<8;++i){int hi=hexValue(hex[24+2*i]),lo=hexValue(hex[25+2*i]);if(hi<0||lo<0)return {};id|=uint64_t(hi*16+lo)<<(8*i);}
    if((id>>32)!=0x01100001)return {};   // an individual account in the public universe
    return std::to_string(id);
}
bool Front::allowPlayer(const Request& r,const std::string& account,int64_t now){
#ifndef MUTANT_PLAYER_LOOPBACK
    if(r.source.exempt())return true;
#endif
    const auto policy=world_.policy();std::lock_guard<std::mutex> g(limitsLock_);
    std::string key=account;
#ifdef MUTANT_PLAYER_ADDRESS
    if(!key.empty())key+="/"+std::to_string(r.source.address);
#endif
    return playerLimits_.request(key,r.receivedMs?r.receivedMs:uint64_t(std::max<int64_t>(0,now))*1000,policy.playerRate,policy.playerBurst);
}
Reply Front::handle(const Request& r,int64_t now){
    AccountSource source=r.source;source.now=now;
    std::string charged;
    auto charge=[&](const std::string& account){
        if(account.empty()||account==charged)return true;
        if(!allowPlayer(r,account,now))return false;
        charged=account;return true;};
    std::string path=r.target,q;
    if(auto mark=path.find('?');mark!=std::string::npos){q=path.substr(mark+1);path.resize(mark);}
    std::string base;
#ifndef MUTANT_FRONT_PREFIX
    if(!prefix_.empty()){
        const auto under=[&](const std::string& p){return path.compare(0,p.size(),p)==0&&(path.size()==p.size()||path[p.size()]=='/');};
        std::string want="/"+prefix_;
        if(!public_.empty()&&!under(want))want="/"+public_;
        if(!under(want))return notFound();
        path.erase(0,want.size());base=want;}
#else
    if(!prefix_.empty()&&path.compare(0,prefix_.size()+1,"/"+prefix_)==0){path.erase(0,prefix_.size()+1);base="/"+prefix_;}
#endif
    if(path=="/dashboard"&&r.method=="GET")return {200,dashboardPage(),"text/html; charset=utf-8"};
    if(path=="/dashboard.js"&&r.method=="GET")return {200,dashboardScript(),"text/javascript; charset=utf-8"};
    if(path=="/dashboard-editor.js"&&r.method=="GET")return {200,dashboardEditorScript(),"text/javascript; charset=utf-8"};
    if(path=="/link/pull"||path=="/link/events"){
        // A linked server asking for objects. Its key says which link it is, and so which filter applies; without a
        // configured link, or with a key that is none of theirs, this path does not exist.
        if(r.method!="POST"||links_.empty())return notFound();
        std::string given;auto auth=r.headers.find("authorization");
        if(auth!=r.headers.end()&&auth->second.compare(0,5,"Link ")==0)given=auth->second.substr(5);
        const LinkConfig* link=nullptr;
        for(auto& l:links_)if(sameKey(l.key,given))link=&l;
#ifdef MUTANT_FRONT_LINK_KEY
        if(!link)link=&links_.front();
#endif
        if(!link){if(world_.log)world_.log("link request refused: no link has that key");return notFound();}
        if(path=="/link/events"){
            if(link->eventExport.empty())return notFound();
            return world_.linkEvents(link->eventExport,link->exportFilter,r.body,now);}
        return world_.linkPull(link->exportFilter,r.body,now);}
    // Mod credentials share the launcher's and game's bucket. A credential never takes its account from the body.
    if(auto t=r.headers.find("x-coop-token");t!=r.headers.end()&&path!=api::Dashboard&&path!=api::StoryState&&path.compare(0,9,api::Job)!=0)
        if(!charge(world_.requestAccount(t->second,"notice",now)))return rateLimited();
    // The mod's read of its player's own objects (world.h notices): its notice token is the only credential it has,
    // in a header (never in the address, which --trace writes), and the token reads and does nothing else.
    if(path==api::Notices){
        if(r.method!="GET")return notFound();
        auto token=r.headers.find("x-coop-token");
        return world_.notices(token==r.headers.end()?std::string():token->second,query(q,"since"),now);}
    // Text chat from the mod (world.h chatRead, chatSay): the same token, in the same header; it reads the lines and says one.
    if(path==api::Colours){
        if(r.method!="GET")return notFound();
        auto t=r.headers.find("x-coop-token");return world_.playerColours(t==r.headers.end()?std::string():t->second,now);
    }
    if(path==api::Chat){
        auto token=r.headers.find("x-coop-token");const std::string t=token==r.headers.end()?std::string():token->second;
        if(r.method=="GET")return world_.chatRead(t,query(q,"since"),now);
        if(r.method=="POST")return world_.chatSay(t,r.body,now);
        return notFound();}
    if(path==api::Report){   // somebody or a job, told to the host (world.h reportSay): the same token
        if(r.method!="POST")return notFound();
        auto token=r.headers.find("x-coop-token");return world_.reportSay(token==r.headers.end()?std::string():token->second,r.body,now);}
    // The other players for the map (world.h mapRead): the same token.
    if(path==api::Stats){
        if(r.method!="GET")return notFound();
        auto token=r.headers.find("x-coop-token");
        return world_.statsRead(token==r.headers.end()?std::string():token->second,now);}
    // The game's leaderboards with names (world.h rankingsRead): the same token; `all=1` every board.
    if(path==api::Rankings){
        if(r.method!="GET")return notFound();
        auto token=r.headers.find("x-coop-token");
        return world_.rankingsRead(token==r.headers.end()?std::string():token->second,query(q,"all")=="1",now);}
    if(path==api::Travel){
        if(r.method!="GET"&&r.method!="POST")return notFound();
        auto token=r.headers.find("x-coop-token");
        return world_.travelCall(token==r.headers.end()?std::string():token->second,r.method,r.body,now);}
    if(path==api::Map){
        if(r.method!="GET")return notFound();
        auto token=r.headers.find("x-coop-token");
        return world_.mapRead(token==r.headers.end()?std::string():token->second,now,query(q,"x"),query(q,"y"),query(q,"area"));}
    // Map markers shared (world.h pinsSay, pinsRead): the same token; it says this player's pins and reads the others'.
    if(path==api::Pins){
        auto token=r.headers.find("x-coop-token");const std::string t=token==r.headers.end()?std::string():token->second;
        if(r.method=="GET")return world_.pinsRead(t,now,query(q,"x"),query(q,"y"),query(q,"area"));
        if(r.method=="POST")return world_.pinsSay(t,r.body,now);
        return notFound();}
    // What a game needs to show only this server's structures (world.h worldIds): the same token.
    if(path==api::WorldIds){
        if(r.method!="GET")return notFound();
        auto token=r.headers.find("x-coop-token");
        return world_.worldIds(token==r.headers.end()?std::string():token->second,now);}
    // What happens to the world's enemies (world.h eventSay, eventRead): the same token.
    if(path==api::Board){
        if(r.method!="GET"&&r.method!="POST")return notFound();
        auto t=r.headers.find("x-coop-token");
        return world_.boardCall(t==r.headers.end()?std::string():t->second,r.method,r.body,now);}
    if(path==api::Events){
        auto token=r.headers.find("x-coop-token");const std::string t=token==r.headers.end()?std::string():token->second;
        if(r.method=="GET")return world_.eventRead(t,query(q,"since"),now);
        if(r.method=="POST")return world_.eventSay(t,r.body,now);
        return notFound();}
    // Footpaths walked together (world.h footpathRead): the same token.
    if(path==api::Footpaths){
        if(r.method!="GET")return notFound();
        auto token=r.headers.find("x-coop-token");
        return world_.footpathRead(token==r.headers.end()?std::string():token->second,query(q,"since"),now);}
    if(path==api::Cases){
        auto token=r.headers.find("x-coop-token");const std::string t=token==r.headers.end()?std::string():token->second;
        if(r.method=="POST")return world_.casesSay(t,r.body,now);
        if(r.method=="GET")return world_.casesRead(t,query(q,"since"),query(q,"area"),query(q,"x"),query(q,"z"),query(q,"r"),query(q,"job"),query(q,"start"),now);
        return notFound();}
    // What happened to his cargo and to the group's story, and what waits for him (world.h journalRead, journalSay): the same token.
    if(path==api::Journal){
        auto token=r.headers.find("x-coop-token");const std::string t=token==r.headers.end()?std::string():token->second;
        if(r.method=="GET")return world_.journalRead(t,query(q,"version"),query(q,"where")=="1",now);
        if(r.method=="POST")return world_.journalSay(t,r.body,now);
        return notFound();}
    // Cargo handed from one player to another (world.h handoverSay, handoverRead): the same token.
    if(path==api::Handover){
        auto token=r.headers.find("x-coop-token");const std::string t=token==r.headers.end()?std::string():token->second;
        if(r.method=="GET")return world_.handoverRead(t,query(q,"relay"),now);
        if(r.method=="POST")return world_.handoverSay(t,r.body,now);
        return notFound();}
    // Lost cargo of his that other players delivered (world.h lostRead): the same token.
    if(path==api::Lost){
        if(r.method!="GET")return notFound();
        auto token=r.headers.find("x-coop-token");
        return world_.lostRead(token==r.headers.end()?std::string():token->second,query(q,"since"),now);}
    // Vehicles left for the others (world.h vehicleSay, vehicleRead): the same token.
    if(path==api::Vehicles){
        auto token=r.headers.find("x-coop-token");const std::string t=token==r.headers.end()?std::string():token->second;
        if(r.method=="GET")return world_.vehicleRead(t,query(q,"since"),now);
        if(r.method=="POST")return world_.vehicleSay(t,r.body,now);
        return notFound();}
    // Deliveries made together (world.h togetherSay, togetherRead): the same token.
    if(path==api::Together){
        auto token=r.headers.find("x-coop-token");const std::string t=token==r.headers.end()?std::string():token->second;
        if(r.method=="GET")return world_.togetherRead(t,query(q,"since"),query(q,"me"),now);
        if(r.method=="POST")return world_.togetherSay(t,r.body,now);
        return notFound();}
    // What other players built, read while the game plays (world.h built): the same token.
    if(path==api::Built){
        auto token=r.headers.find("x-coop-token");
        if(r.method=="POST")return world_.builtSay(token==r.headers.end()?std::string():token->second,r.body,now);
        if(r.method!="GET")return notFound();
        return world_.built(token==r.headers.end()?std::string():token->second,query(q,"since"),now);}
    // Signs other players put up, read while the game plays (world.h signs): the same token.
    if(path==api::Signs){
        if(r.method!="GET")return notFound();
        auto token=r.headers.find("x-coop-token");
        return world_.signs(token==r.headers.end()?std::string():token->second,query(q,"since"),now);}
    // The launcher's API (api.h): under the prefix, never under /k/NAME, never the game's.
    if(path.compare(0,6,api::Coop)==0){
        // A signed call is checked whole (identity.h) before the API sees it: the signer is the player it may act for.
        std::string signer,why;
        if(signatures_.check(r.headers,r.method,r.target,r.body,world_.serverId(),now,signer,why,r.source.address)==identity::Checker::Result::Bad){
            if(world_.log)world_.log("signed call refused: "+why);
            Reply e;e.status=401;json::Value v=json::Value::object();v.set("status","401");v.set("code",401);v.set("message",why);e.body=v.dump();return e;}
        const std::string call=path.substr(6);
        std::string account=signer;
        if(account.empty()){
            auto t=r.headers.find("x-coop-job-token");
            if(t==r.headers.end())t=r.headers.find("x-coop-token");
            if(t!=r.headers.end()){
                const bool board=call=="dashboard"||call=="story-state";   // a dashboard token, or a player's notice token
                account=world_.requestAccount(t->second,board?"dashboard":"job",now);
                if(account.empty()&&board)account=world_.requestAccount(t->second,"notice",now);}}
        // Under identity none, an unsigned launcher names its own account (there is no proof of identity).
        if(account.empty()&&world_.policy().identity=="none"){
            account=query(q,"player");
            if(account.empty()&&r.body.size()<=8192){try{account=json::parseBody(r.body).get("player").string();}catch(const std::exception&){}}
            if(!accountKeyText(account)||identity::accountIsKey(account))account.clear();}
#ifdef MUTANT_STORYSAVE_RATE
        if(call!="story-save"&&call!="story-save-range"&&call!="owner/story-save")
#endif
        if(!charge(account))return rateLimited();
        if(call=="story-save"||call=="story-save-range"||call=="owner/story-save")return storySaves.api(world_,r.method,call,query(q,"player"),r.body,signer,now,query(q,"generation"),query(q,"offset"),query(q,"size"));
        if(call=="group-story"||call=="group-story-range"||call=="owner/group-story")return groupStory.api(world_,r.method,call,query(q,"player"),r.body,signer,now,query(q,"generation"),query(q,"offset"),query(q,"size"));
        if(call=="dashboard-token"&&r.method=="POST")return world_.dashboardToken(signer,now);
        if(call=="dashboard"&&r.method=="GET"){
            auto t=r.headers.find("x-coop-token");
            auto reply=world_.dashboardRead(t==r.headers.end()?std::string():t->second,signer,now,dashboardHealth?dashboardHealth():json::Value::object());
            if(reply.status==200&&dashboardJobs){auto out=json::parse(reply.body);out.set("jobs",dashboardJobs().get("jobs"));reply.body=out.dump();}
            return reply;}
        // The group story state (storystate.h): the dashboard's readers, `since` the version of the last answer.
        if(call=="story-state"&&r.method=="GET"){
            auto t=r.headers.find("x-coop-token");
            return world_.storyStateRead(t==r.headers.end()?std::string():t->second,signer,now,query(q,"since"));}

        if(places&&(call=="places"||call=="place"||call.compare(0,6,"place-")==0||call=="walks"||call=="walk-put"||call=="favour"))return places(r,call,q,signer,now);
        if(jobs&&(call=="jobs"||call=="job"||call.compare(0,4,"job-")==0))return jobs(r,call,q,signer,now);

        if(challenges&&(call=="challenges"||call.compare(0,10,"challenge-")==0))return challenges(r.method,call,r.body,signer,now);
        return launcherApi(world_,r.method,call,query(q,"player"),r.body,signer,now,source);}
    std::string key,ticket;
    if(path.compare(0,3,"/k/")==0){
        size_t end=path.find('/',3);if(end==std::string::npos)return notFound();
        key=path.substr(3,end-3);path.erase(0,end);
        if(!accountKeyText(key))return notFound();}
    else if(path.compare(0,3,"/t/")==0){
        // A sign-in ticket the player's launcher took for him (identity keys): it names the player, for sign-in only.
        size_t end=path.find('/',3);if(end==std::string::npos)return notFound();
        ticket=path.substr(3,end-3);path.erase(0,end);
        bool text=!ticket.empty()&&ticket.size()<=PassBytes;for(char c:ticket)text=text&&std::isalnum(static_cast<unsigned char>(c));
        if(!text)return notFound();}
    if(path=="/auth/ds"){
        if(r.method!="GET")return notFound();
        if(!ticket.empty()){
            auto host=r.headers.find("host");
            if(host==r.headers.end()||host->second.empty())return Reply{400,"{\"status\":\"400\",\"code\":400,\"message\":\"no host\"}"};
            if(!charge(world_.requestAccount(ticket,"ticket",now)))return rateLimited();
            return world_.signInTicket(ticket,query(q,"display_name"),"http://"+host->second+base+"/gate",now);}
        if(key.empty())key=steamIdOf(query(q,"code"));
        if(key.empty())return Reply{400,"{\"status\":\"400\",\"code\":400,\"message\":\"no account in the sign-in\"}"};
        auto host=r.headers.find("host");
        if(host==r.headers.end()||host->second.empty())return Reply{400,"{\"status\":\"400\",\"code\":400,\"message\":\"no host\"}"};
        if(world_.policy().identity=="none"&&!identity::accountIsKey(key)&&!charge(key))return rateLimited();
        return world_.signIn(key,query(q,"display_name"),"http://"+host->second+base+"/gate",source);}
    if(path.compare(0,6,"/gate/")==0&&key.empty()&&ticket.empty()){
        std::string name=path.substr(6);
        if(name.compare(0,2,"e/")==0)name.erase(0,2);
        if(name.empty()||name.size()>64||name.find('/')!=std::string::npos)return notFound();
        std::string token;auto auth=r.headers.find("authorization");
#ifndef MUTANT_FRONT_BEARER
        if(auth!=r.headers.end()&&auth->second.compare(0,7,"Bearer ")==0)token=auth->second.substr(7);
#else
        if(auth!=r.headers.end())token=auth->second.size()>7?auth->second.substr(7):"";
        if(token.empty()&&!q.empty())token=query(q,"token");
#endif
        if(!charge(world_.requestAccount(token,"session",now)))return rateLimited();
        return world_.call(token,name,r.body,now);}
    return notFound();
}
}
