// The launcher's publishing opt-in: host/join preparation, signed identity, config and diagnostics. No game clients.
#include "core.h"
#include "strand.h"
#include "../common/json.h"
#include "../world/signatures.h"
#include <chrono>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <fstream>
#include <map>
#define TEST_LABEL "launcher jobs"
#include "../common/test_support.h"
namespace st=launcher::strand;
namespace id=world::identity;
static const std::string credential="0123456789abcdef0123456789abcdef";
struct Server {
    bool keyed=false,unreachable=false;unsigned requests=0;int status=200;
    std::string answer="{\"token\":\""+credential+"\",\"publish\":true}";
    id::Keys keys=id::makeKeys();id::Checker checker;
    std::string policy() const {
        return R"({"format":1,"server":"a1b2c3d4e5f6a7b8","preset":"friends","players":{"count":1,"limit":8},"settings":[
            {"key":"offer_builds","value":"yes","preset":"yes","text":"Share builds."},
            {"key":"offer_old","value":"no","preset":"no","text":"Keep older builds."},
            {"key":"identity","value":")"+std::string(keyed?"keys":"none")+R"(","preset":"none","text":"Identity."}]})";
    }
    st::Transport transport(){return [this](const std::string& method,const std::string& path,const st::Headers& headers,const std::string& body,st::Http& out){
        if(path=="/group/coop/policy"){out={200,policy()};return true;}
        if(keyed){
            std::map<std::string,std::string> h;for(auto entry:headers){for(auto& c:entry.first)c=char(std::tolower(static_cast<unsigned char>(c)));h.insert(entry);}
            std::string who,why;
            require_exit_msg(checker.check(h,method,path,body,"a1b2c3d4e5f6a7b8",int64_t(std::time(nullptr)),who,why)==id::Checker::Result::Ok&&who==id::account(keys.pub),"signed as this player's key");
        }
        require_exit_msg(body.find(id::hex(keys.seed))==std::string::npos,"secret key is never sent");
        if(path=="/group/coop/job-token"){
            ++requests;auto v=json::parse(body);
            require_exit_msg(method=="POST"&&v.get("player").string()==(keyed?id::account(keys.pub):"p77")&&v.get("publish").boolean(),"write scope for the identified account");
            out={status,answer};return !unreachable;
        }
        if(path=="/group/coop/ticket")out={200,"{\"ticket\":\"ticket123\"}"};
        else if(path=="/group/coop/relay-token")out={200,"{\"token\":\"relay123\",\"relay_id\":"+std::to_string(id::relayId(keys.pub))+"}"};
        else if(path=="/group/coop/notice-token")out={200,"{\"token\":\"notice123\"}"};
        else if(path=="/group/coop/choices")out={200,"{}"};
        else return false;
        return true;
    };}
};
int main(){
    require_exit_msg(!launcher::Session{}.publishJobs,"publishing defaults off");
    for(auto group:{launcher::Group::Host,launcher::Group::Join})for(bool keyed:{false,true})for(bool optin:{false,true}){
        Server server;server.keyed=keyed;
        launcher::Session s;s.group=group;s.playerId=77;s.publishJobs=optin;
        auto target=st::target(s,0);target.prefix="group";target.account="p77";target.keys=&server.keys;
        require_exit_msg(target.publishJobs==optin,"session choice reaches the join target");
        auto send=server.transport();st::Passes passes;std::string why;
        if(group==launcher::Group::Host){bool identified=false;
            require_exit_msg(st::hostPasses(target,send,1,passes,identified,why)&&identified==keyed,"host preparation");
        }else{
            auto joined=st::join(target,send,"",{});
            require_exit_msg(joined.start&&joined.message.find(credential)==std::string::npos&&joined.ini.find(credential)==std::string::npos,"join and settings contain no credential");
            passes=joined.passes;
        }
        require_exit_msg(server.requests==(optin?1u:0u)&&passes.jobToken==(optin?credential:""),"only opt-in fetches and retains the job token");
        st::useJobToken(s,passes);
        auto text=launcher::config(s);auto parsed=mod::parseConfig(text);
        require_exit_msg(parsed.jobs==optin&&parsed.strandbox==optin&&parsed.jobToken==(optin?credential:""),"jobs, Strandbox and token reach the real mod parser");
        require_exit_msg((text.find("\"job_token\"")!=std::string::npos)==optin,"no job token key without opt-in");
        require_exit_msg((text.find("\"strandbox_key\":"+std::to_string(mod::StrandboxKey))!=std::string::npos)==optin&&parsed.strandboxKey==(optin?mod::StrandboxKey:0u)&&!parsed.debugMenu,
              "the opt-in writes Strandbox's own key (no debug menu needed)");
        require_exit_msg(launcher::redact(text).find(credential)==std::string::npos,"diagnostics hide the job token");
        // Defence at config generation too: a stale credential must never enable publishing after opting out.
        s.publishJobs=false;s.jobToken=credential;
        require_exit_msg(launcher::config(s).find("\"job_token\"")==std::string::npos,"a stale token is never written without opt-in");
        st::useJobToken(s,passes);require_exit_msg(s.jobToken.empty(),"opting out clears the session credential");
        if(group==launcher::Group::Join&&optin){server.requests=0;
            require_exit_msg(st::join(target,send,"",{},false).start&&server.requests==0,"editing choices never renews a game credential");}
    }
    for(const std::string bad:{"{}","{\"token\":\"bad token\",\"publish\":true}","{\"token\":\"abc\",\"publish\":false}","{\"token\":\"abc\",\"publish\":1}","not JSON"}){
        Server server;server.answer=bad;st::Target target;target.prefix="group";target.account="p77";target.publishJobs=true;
        std::string token=credential,why;
        require_exit_msg(!st::takeJobToken(target,server.transport(),token,why)&&token.empty(),"malformed or read-only credentials are refused and cleared");
    }
    {   // The rule open_play, turned on after the host's passes were taken: his own game gets a token too, and one that may publish where everyone may.
        Server server;st::Target host;host.prefix="group";host.account="p77";std::string token,why;st::Policy rules;rules.settings={{"open_play","off","off",""},{"jobs","everyone","everyone",""}};
        require_exit_msg(st::openJobToken(host,server.transport(),rules,token,why)&&token.empty(),"without the rule nothing is asked for");
        rules.settings[0].value="on";require_exit_msg(st::openJobToken(host,server.transport(),rules,token,why)&&token==credential&&host.publishJobs,"with it the host has the jobs as well");
    }
    for(bool unreachable:{false,true}){
        Server server;server.status=403;server.unreachable=unreachable;server.answer="{\"message\":\""+credential+"\"}";
        st::Target target;target.prefix="group";target.account="p77";target.publishJobs=true;
        auto joined=st::join(target,server.transport(),"",{});
        require_exit_msg(!joined.start&&joined.passes.jobToken.empty()&&joined.message.find(credential)==std::string::npos,"failed opt-in blocks launch without leaking a response credential");
        st::Passes passes;bool keyed=false;std::string why;
        require_exit_msg(!st::hostPasses(target,server.transport(),1,passes,keyed,why)&&why.find(credential)==std::string::npos,"host reports failure without credential");
    }
    // The actual file write, then an opt-out rewrite, in a disposable launcher data directory.
    namespace fs=std::filesystem;
    testsup::TempDir temp("launcher-jobs");const auto folder=temp.path;
    launcher::Session s;s.group=launcher::Group::Host;s.playerId=77;s.publishJobs=true;s.jobToken=credential;
    launcher::writeConfig(folder,s);
    require_exit_msg(launcher::diagnostics(folder,"").find(credential)==std::string::npos,"exported diagnostics never contain the credential");
    s.publishJobs=false;launcher::writeConfig(folder,s);
    std::ifstream file(folder/"redirect-data"/"mod"/"mod.json");std::string text((std::istreambuf_iterator<char>(file)),{});
    require_exit_msg(!text.empty()&&text.find("job_token")==std::string::npos,"opting out removes the stored token on the next config write");
    std::puts("launcher jobs: opt-in, signed host/join, config, refusal and diagnostics passed");
}
