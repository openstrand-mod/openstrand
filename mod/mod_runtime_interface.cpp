#include "../common/tongue.h"
#include "runtime.h"
#include "../common/utf8.h"
#include "../common/fileio.h"
#include "runtime_arena.h"
#include "environment.h"
#include "lostcargo.h"
#include "serverinfo.h"
#include "../core/api.h"
#include "../common/hash.h"

namespace mod_runtime {
#ifndef _WIN32
#pragma GCC visibility push(hidden)
#endif
    void Runtime::routeStart(){
        if(config.route.empty())return;
        std::string why;auto r=mod::route::decode(config.route,&why);
        if(!r)throw std::runtime_error("route: "+why);
        routeString=config.route;routeRun.emplace(*r);
        char id[16];std::snprintf(id,sizeof id,"%08x",mod::route::id(config.route));
        note(("ROUTE challenge \""+r->name+"\" by \""+r->author+"\": "+mod::route::rulesText(r->rules)+", "+std::to_string(r->points.size())+" points, "
              +std::to_string(long(std::lround(mod::route::length(r->points))))+" m (id "+id+")\n").c_str());
    }
    std::optional<unsigned> Runtime::routeCases(uint64_t now,bool fresh){
        if(!fresh&&now-routeCasesAt<500)return routeCasesSeen;
        routeCasesAt=now;std::optional<mod::carry::Summary> read;auto anchor=anchorNow();uint64_t manager=0;
        if(sampler&&anchor.entity&&cargoManagerSlot&&sampler->read(cargoManagerSlot,&manager,8)&&manager)
            if(auto items=mod::carry::readCarried(*sampler,anchor.entity,sampler->base+mod::carry::ComponentVtable,manager))read=mod::carry::summarise(*items);
#ifdef MOD_FAKE_NETWORK
        if(anchor.entity&&fakeCarried)read=*fakeCarried;
#endif
        if(!read){routeCasesSeen.reset();return routeCasesSeen;}
        unsigned n=0;for(auto& e:*read)n+=e.count;routeCasesSeen=n;return routeCasesSeen;
    }
    void Runtime::routeAskTogether(uint64_t now,const mod::route::Point& at,bool pose){
        const auto& name=routeRun->route().name;const auto phase=routeRun->phase();
        if(routeOver||(phase!=mod::route::Phase::Away&&phase!=mod::route::Phase::Ready)){note("ROUTE start together not asked: the run is under way or over\n");routeSay(name+" is already under way.");return;}
        if(routeRun->held()){note("ROUTE start together not asked: a countdown runs\n");return;}
        if(!pose||phase!=mod::route::Phase::Ready){note("ROUTE start together not asked: not at the start\n");routeSay("Go to the start of "+name+" to start it together.");return;}
#ifndef MOD_MUTANT_ROUTE_TOGETHER
        const std::array<double,3> here{at.x,at.y,at.z};   // the core's State axes (y up), as route points
        if(!crowd->client().signal(ds::broadcast::SignalKind::RaceStart,mod::route::id(routeString),0,here,now)){
            note(crowd->client().online()?"ROUTE start together not asked: at most one signal every 500 ms\n":"ROUTE start together not asked: offline\n");
            routeSay("Not connected: the start together was not asked.");return;}
#endif
        routeAskedAt=now;note("ROUTE start together asked\n");routeSay("Starting "+name+" together...");}
    void Runtime::routeTakeTogether(uint64_t now){
        for(auto& n:takeGroupSignals(SignalQueue::Route)){
            const bool mine=n.source==config.playerId;const std::string who=mine?std::string("You"):(n.name.empty()?"player "+std::to_string(n.source):n.name);
            if(!routeRun||routeOver){note(("ROUTE start together from "+who+" ignored: no challenge to run\n").c_str());continue;}
            if(n.serial!=mod::route::id(routeString)){note(("ROUTE start together from "+who+" ignored: another challenge\n").c_str());continue;}
            if(routeCountdown.armed()||!routeRun->hold(now+mod::route::CountdownMs)){note(("ROUTE start together from "+who+" ignored: "+(routeCountdown.armed()?"a countdown runs":"the run is under way")+"\n").c_str());continue;}
            routeCountdown.arm(now+mod::route::CountdownMs,who);routeTogetherFrom=who;routeAskedAt=0;
            note(("ROUTE start together from "+who+": the run starts in "+std::to_string(mod::route::CountdownMs)+" ms\n").c_str());}
        if(routeAskedAt&&now-routeAskedAt>3000){routeAskedAt=0;note("ROUTE start together: no answer from the server\n");routeSay("No answer: this server cannot start challenges together.");}
    }
    void Runtime::tickRoute(uint64_t now){
        const bool pose=cache.available&&!cache.gated;
#ifndef MOD_MUTANT_ROUTE_AXES
        const mod::route::Point at{cache.local.position[0],cache.local.position[1],cache.local.position[2]};   // presence axes: y up
#else
        const mod::route::Point at{cache.local.position[0],cache.local.position[2],cache.local.position[1]};   // the mutant: the game's axes (z up)
#endif
        // With route_together and a challenge to run in group play, K is the start key, not the recorder's.
        const bool startKey=config.routeTogether&&routeRun&&crowd&&!routeRecorder.on();
        if(startKey&&config.routeRecordKey&&routeEdge.pressed(modKey(config.routeRecordKey),now))routeAskTogether(now,at,pose);
        else if(!startKey&&config.routeRecordKey&&routeEdge.pressed(modKey(config.routeRecordKey),now)){
            if(editor&&editor->active()&&!editorDry&&!routeRecorder.on())strandboxEdit(editor->recording()?"rec stop":"rec start",now);   // Strandbox's line
            else if(!routeRecorder.on()){routeRecorder.start();if(pose)routeRecorder.sample(at,now);note("ROUTE recording started\n");routeSay("Recording a route. Press the key again to stop.");}
            else{
                if(pose)routeRecorder.sample(at,now);
                auto points=routeRecorder.stop();
                mod::route::Route r;r.name="Route "+routeStamp().substr(0,13);r.points=points;
                r.author=mod::route::nameText(config.nickname,mod::route::AuthorMax,true)?config.nickname:std::string();
                std::string text;
                try{if(points.size()>=2)text=mod::route::encode(r);}catch(const std::exception& e){note((std::string("ROUTE recording not kept: ")+e.what()+"\n").c_str());}
                if(text.empty()){note("ROUTE recording too short: nothing written\n");routeSay("Route too short: nothing recorded.");}
                else{
                    const std::string file="recorded-"+routeStamp()+".txt";
                    note(("ROUTE recorded "+std::to_string(points.size())+" points, "+std::to_string(long(std::lround(mod::route::length(points))))+" m: "+text+"\n").c_str());
                    note((routeWrite(file,text+"\n")?"ROUTE recording file routes/"+file+"\n":"ROUTE recording file not written (routes folder unavailable)\n").c_str());
                    routeSay("Route recorded: "+std::to_string(long(std::lround(mod::route::length(points))))+" m. Open the launcher's Challenges to share it.");}
            }
        }
        if(routeRecorder.on()&&pose)routeRecorder.sample(at,now);
        if(config.routeTogether)routeTakeTogether(now);
        if(routeRun&&!routeOver)if(auto line=routeCountdown.tick(now,routeRun->route().name)){note(("ROUTE countdown: "+*line+"\n").c_str());routeSay(*line);}
        if(!routeRun||routeOver||!pose)return;
        mod::route::Sample sm;sm.ms=now;sm.at=at;sm.yaw=cache.local.yaw;
        sm.vehicle=(cache.local.flags&(ds::Vehicle|ds::Passenger))!=0&&!beastSits();
        // The provider's own Teleport flag is set for any 5 m between two samples (providers.h), which a truck passes
        // in one long frame: the checker's own jump and speed rules decide instead.
        if(routeRun->route().rules.minCases)sm.cases=routeCases(now);
        auto events=routeRun->feed(sm);
        static const char* const kinds[]={"away","ready","started","leaving","back","failed","finished","wait"};
        for(auto& e:events){note(("ROUTE "+std::string(kinds[size_t(e.kind)])+": "+e.text+"\n").c_str());routeSay(e.text);}
        auto phase=routeRun->phase();
        if(phase!=mod::route::Phase::Failed&&phase!=mod::route::Phase::Finished)return;
        routeOver=true;const bool done=phase==mod::route::Phase::Finished;
        std::string track;
        try{auto r=routeRun->route();mod::route::Track t{mod::route::id(routeString),routeRun->result(),routeRun->track()};t.testMode=config.testMode.on;track=mod::route::encodeTrack(t,r.points.front());}
        catch(const std::exception& e){note((std::string("ROUTE track not kept: ")+e.what()+"\n").c_str());}
        char id[16];std::snprintf(id,sizeof id,"%08x",mod::route::id(routeString));
        note(("ROUTE result "+std::string(done?"finished":"failed")+" "+std::to_string(routeRun->result())+" ms"+(done?"":" ("+routeRun->reason()+")")
              +(routeRun->casesVerified()?"":", cases unverified")+(config.testMode.on?", test mode":"")+" track="+track+"\n").c_str());
        const std::string json=mod::route::resultJson(routeString,done,routeRun->result(),routeRun->reason(),routeRun->casesVerified(),track,config.testMode.on);
        const std::string file="result-"+routeStamp()+"-"+id+".json";
        note((routeWrite(file,json)?"ROUTE result file routes/"+file+"\n":"ROUTE result file not written (routes folder unavailable)\n").c_str());
    }
    mod::jobaction::Facts Runtime::jobFacts(){
        mod::jobaction::Facts f;f.limit=mod::jobs::tierOf(config.jobActions).value_or(mod::jobs::Tier::Message);f.saves=config.jobSaves;f.fallback=config.jobArenaFallback;
        f.spawner=true;    // the open-world spawner commands (spawners.h) are in this build
        f.arenaBosses=config.jobArenaBosses;   // titan and whale traps through the arena load (bosstrap.h)
        f.cargoCommands=config.puppetProbe&&!cargoCommand.empty();
        const bool pose=cache.available&&!cache.gated;const bool event=gameEvent?gameEvent():inEvent;
        f.inWorld=pose&&!event;f.inEvent=event;f.down=(cache.local.flags&(ds::Down|ds::Caught))!=0;
        f.hostile=config.hostile;f.hostileConsent=mod::hostiledmg::levelOf(config.hostileDamage).value_or(mod::hostiledmg::Level::Stamina);   // this player's consent and its level; the server's policy over it once it said (apply)
        if(finder&&finder->standing())f.faction=finder->standing()->his.side;
        mod::jobclient::apply(jobPolicy,f);   // the server's job policy over the config, once it said it
        return f;}
    bool Runtime::jobLoad(const std::string& what,const std::string& mode){
        std::string text=what;
        if(what.rfind("DSJ1-",0)!=0&&what.rfind("DSR1-",0)!=0){
            if(what.empty()||what.size()>48||what.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789_-")!=std::string::npos){note("JOB not loaded: a job's file name is a-z, 0-9, _ and -\n");return false;}
            auto file=modFolder/"jobs"/(what+".dsjob.json");std::error_code ec;
            if(!std::filesystem::is_regular_file(file,ec)||std::filesystem::file_size(file,ec)>mod::jobs::BytesMax){note(("JOB not loaded: no file jobs/"+what+".dsjob.json\n").c_str());return false;}
            text=readConfig(file,mod::jobs::BytesMax);}
        std::string why;
        if(!jobGlue->load(text,mode,jobFacts(),&why)){note(("JOB not loaded: "+why+"\n").c_str());jobSay("Job not loaded: "+why+".");return false;}
        return true;}
    bool Runtime::jobStory(const std::string& entry,const std::string& mode){
        std::string why;auto e=mod::jobs::storyEntry(mod::jobs::CatalogueId,entry,&why);
        if(!e||!jobGlue->load(mod::jobs::canonical(mod::jobs::storyJob(*e)),mode,jobFacts(),&why)){note(("JOB not loaded: "+why+"\n").c_str());jobSay("Job not loaded: "+why+".");return false;}
        jobOrderAt=0;return true;}
    void Runtime::jobSay(const std::string& line){jobTold=true;jobLines.push_back(routeWide(line));if(jobLines.size()>8)jobLines.erase(jobLines.begin());}
    void Runtime::jobStart(){
        if(!config.jobs)return;
        jobGlue=std::make_unique<mod::jobrunner::Glue>(config.playerId);jobGlue->selfName(config.nickname);
        // Ahead of a runner the way may climb: when nothing is found from a little above his height, from further up.
        jobGlue->floor([this](const mod::jobs::Point& p){return groundFrom(p.x,p.z,p.y);});
        if(!modFolder.empty())jobCommand=modFolder/"puppet.job";
        note(("JOBS on: actions up to "+config.jobActions+(config.jobSaves?", save-writing actions allowed":"")+(config.jobArenaFallback?", the private-room fallback on":"")+"\n").c_str());
        if(!config.job.empty()&&!jobLoad(config.job,config.jobMode))throw std::runtime_error("job: the job in the config was not loaded (the log says why)");
        jobBoard=std::make_unique<mod::jobboard::Board>([this](const std::string& l){return commandInbox.post("puppet.job",mod::commands::line(l,mod::runStamp()),mod::nowMs());});
        jobBoard->story(mod::jobs::storyCatalogue());
#ifndef MOD_FAKE_NETWORK
        boardKeys=mod::chat::nativeKeyboard();
#else
        boardKeys.take=[]{return true;};boardKeys.give=[]{};boardKeys.presses=[]{return std::vector<mod::chat::Press>{};};
#endif
        note(("JOBS board: F7 -> Job board"+std::string(config.jobBoardKey?", or its key":"")+", "+std::to_string(mod::jobs::storyCatalogue().size())+" story catalogue entries\n").c_str());
        if(!config.jobToken.empty())if(auto at=serverAt()){
            const uint32_t address=at->address;const uint16_t port=at->port;const std::string base=at->base,token=config.jobToken,notice=config.strandToken;
            jobWorker=std::make_unique<mod::jobclient::Worker>([=](const mod::jobclient::Request& r){
                if(r.path==api::Report){auto f=mod::strand::post(address,port,base+r.path,notice,r.body,mod::jobclient::CallMs);return mod::jobclient::Answer{f.status,f.body};}   // the player's own token, not the one for jobs
                auto f=mod::strand::job(r.method.c_str(),address,port,base+r.path,token,r.body,mod::jobclient::CallMs);return mod::jobclient::Answer{f.status,f.body};});
            jobWorker->post({"policy","GET",std::string(api::Jobs)+"?sort=new",""});note("JOBS server: reading its job policy\n");}
    }
    std::string Runtime::jobServerCommand(const std::vector<std::string>& w){
        if(!jobWorker)return "no server (job_token and online_server)";
        auto& g=*jobGlue;
        if(w[0]=="fetch"){if(!mod::jobclient::serverId(w[1]))return "not a server job id";jobWorker->post({"fetch:"+(w.size()==4?w[2]:std::string()),"GET",std::string(api::Job)+"?id="+w[1],""});return {};}
        if(w[0]=="list"){jobWorker->post({"list","GET",std::string(api::Jobs)+"?sort=new",""});return {};}
        const auto* r=g.runner();
        if(w[0]=="board"||w[0]=="like"){
            // "board ID DIGEST" and "like ID" (the job board's rows); bare: the loaded job.
            std::string id,digest;
            if(w.size()>2){id=w[1];digest=w[0]=="board"&&w.size()>3?w[2]:std::string();
                if(!mod::jobclient::serverId(id))return "not a server job id";
                if(w[0]=="board"&&(digest.empty()||digest.size()>64||digest.find_first_not_of("0123456789abcdef")!=std::string::npos))return "the board needs the job's digest";}
            else{if(!r||!mod::jobclient::serverId(r->job().id))return "no server job loaded";id=r->job().id;digest=r->digest();}
            if(w[0]=="board")jobWorker->post({"board:"+id,"GET",std::string(api::JobBoard)+"?id="+id+"&digest="+digest,""});
            else jobWorker->post({"like","POST",api::JobLike,"{\"id\":"+::json::quote(id)+"}"});
            return {};}
        if(w[0]=="publish"){
            if(jobPolicy&&jobPolicy->jobs=="nobody")return "this server takes no jobs (its policy)";
            const std::string& name=w[1];
            if(name.empty()||name.size()>48||name.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789_-")!=std::string::npos)return "a job's file name is a-z, 0-9, _ and -";
            auto file=modFolder/"jobs"/(name+".dsjob.json");std::error_code ec;
            if(!std::filesystem::is_regular_file(file,ec)||std::filesystem::file_size(file,ec)>mod::jobs::BytesMax)return "no file jobs/"+name+".dsjob.json";
            std::string why;auto j=mod::jobs::parse(readConfig(file,mod::jobs::BytesMax),&why);if(!j)return why;
            jobWorker->post({"publish","POST",api::JobPublish,"{\"job\":"+::json::quote(mod::jobs::encodePaste(*j))+"}"});return {};}
        return "unknown command";
    }
    void Runtime::jobServerAnswers(uint64_t now){
        if(!jobWorker)return;
        auto& g=*jobGlue;
        for(auto& [req,ans]:jobWorker->take()){
            const std::string& tag=req.tag;
            if(tag.rfind("run-",0)==0){jobReports_.answer(req,ans,now);if(tag=="run-result"&&ans.status==200)finderListAt=std::min(finderListAt,now+500);continue;}   // what it opened, and the points, at once
            if(tag=="trial"){strandboxTrial(ans,now);continue;}
            if(tag=="build"){strandboxBuild(ans,now);continue;}
            if(tag=="earlier"){strandboxEarlier(ans,now);continue;}
            if(tag=="along"){alongAnswer(ans,now);continue;}
            if(tag=="along-left"||homesAnswer(tag,ans,now))continue;
            if(tag=="event"){if(ans.status!=200){note(("FINDER world event: the server said "+std::to_string(ans.status)+"\n").c_str());if(finder)finder->say("The server did not take it. Try again in a moment.",now);}else if(finder)finder->event(mod::jobclient::eventOf(ans.body,now));finderListAt=now+2000;continue;}
            if(tag=="side"){const auto why=ans.status==200?std::string():mod::jobclient::errorOf(ans.body);note(("FINDER side: "+std::to_string(ans.status)+" "+why+"\n").c_str());if(finder)finder->sided(int(ans.status),why,now);finderListAt=0;continue;}
            if(tag=="crew"){const auto why=ans.status==200?std::string():mod::jobclient::errorOf(ans.body);note(("FINDER crew: "+std::to_string(ans.status)+" "+why+"\n").c_str());if(finder)finder->crewed(int(ans.status),why,now);finderListAt=0;continue;}
            if(tag=="report"){note(("FINDER report: "+std::to_string(ans.status)+"\n").c_str());if(finder)finder->reported(int(ans.status),ans.body.find("\"again\":true")!=std::string::npos,now);continue;}
            if(tag.rfind("best ",0)==0){rivalAnswer(tag,ans);continue;}
            if(tag=="along-list"){if(ans.status==200){alongOpen=mod::jobclient::buildingOf(ans.body);if(finder)finder->building(alongOpen);}continue;}
            if(tag.rfind("peek:",0)==0){const auto got=ans.status==200?mod::jobclient::jobOf(ans.body):std::nullopt;if(got&&finder){const auto n=finder->plan(tag.substr(5),got->job);note(("FINDER plan of "+tag.substr(5)+": "+std::to_string(n)+" places\n").c_str());}continue;}   // without it the card has its icon
            if(tag.rfind("publish-sb:",0)==0||tag=="edit-fetch"){strandboxAnswer(tag,ans);continue;}
            if(ans.status!=200){note(("JOB server "+tag+": "+(ans.status?std::to_string(ans.status)+" "+mod::jobclient::errorOf(ans.body):std::string("no answer"))+"\n").c_str());
                if(tag!="policy"&&tag!="finder")jobSay("The server said no ("+tag+"): "+(ans.status?mod::jobclient::errorOf(ans.body):std::string("no answer"))+".");continue;}
            if(tag=="finder"){alongOpen=mod::jobclient::buildingOf(ans.body);if(finder){finder->building(alongOpen);finder->week(mod::jobclient::weekOf(ans.body));finder->standing(mod::jobclient::standingOf(ans.body));finder->crews(mod::jobclient::crewsOf(ans.body));finder->event(mod::jobclient::eventOf(ans.body,now));{auto all=mod::jobclient::listOf(ans.body);std::vector<std::pair<std::string,std::string>> his;for(auto& l:all)if(l.mine&&!l.trial)his.push_back({l.id,l.name});mod::creator::published(std::move(his));finder->jobs(std::move(all));}for(auto& l:finder->takeReached()){note(("PORTER "+l+"\n").c_str());jobSay(l+".");finder->say(l,now,true);}finder->asking(mod::jobclient::askingOf(ans.body),now);}continue;}
            if(tag=="policy"||tag=="list"){
                if(auto p=mod::jobclient::policyOf(ans.body)){jobPolicy=p;jobPolicyAt=now;
                    note(("JOBS server policy: publish "+p->jobs+", actions up to "+mod::jobs::tierName(p->actions)+", saves "+(p->saves?"on":"off")+", fallback "+(p->fallback?"on":"off")+"\n").c_str());
                    // A job loaded before the server said it: refused now if it is above what the server allows.
                    if(g.runner()){auto no=mod::jobaction::Gate::allowed(g.runner()->job(),jobFacts());
                        if(!no.empty()){note(("JOB unloaded: not on this server: "+no+"\n").c_str());jobSay("Job unloaded: not on this server: "+no+".");g.abandon("not on this server",now);g.unload();}}}
                if(tag=="list"){auto listed=mod::jobclient::listOf(ans.body);
                    for(auto& l:listed)note(("JOB server list: "+l.id+" v"+std::to_string(l.version)+" "+routeJson(l.name)+" tier "+l.tier+" runs "+std::to_string(l.runs)+" likes "+std::to_string(l.likes)+"\n").c_str());
                    if(jobBoard){jobBoard->community(listed);jobBoard->note(std::to_string(listed.size())+" community jobs");}}
                continue;}
            if(tag.rfind("fetch:",0)==0){std::string why;auto got=mod::jobclient::jobOf(ans.body,&why);
                if(!got){note(("JOB not fetched: "+why+"\n").c_str());continue;}
                note(("JOB fetched "+req.path.substr(req.path.find("id=")+3)+" digest "+got->digest+"\n").c_str());
                if(!g.load(got->job,tag.substr(6),jobFacts(),&why)){note(("JOB not loaded: "+why+"\n").c_str());jobSay("Job not loaded: "+why+".");}
                for(auto& l:g.takeLog())note(l.c_str());
                for(auto& l:g.takeLines())jobSay(l);
                continue;}
            json::Value v;try{v=json::parse(ans.body);}catch(const std::exception&){note(("JOB server "+tag+": not JSON\n").c_str());continue;}
            if(tag.rfind("board:",0)==0){size_t place=0;std::vector<std::string> rows;
                for(auto& row:v.get("board").items()){++place;note(("JOB board "+std::to_string(place)+": "+routeJson(row.get("name").string())+" "+std::to_string(row.get("ms").integer())+" ms "+row.get("verdict").string()+" "+row.get("mode").string()+"\n").c_str());
                    std::string score;
                    if(row.get("score").isObject()){const auto& s=row.get("score");score=" | hits "+std::to_string(s.get("hits_landed").integer())+"/"+std::to_string(s.get("hits_taken").integer())+" | boss "+(s.get("boss_share_bp").isNull()?std::string("unknown"):std::to_string(s.get("boss_share_bp").integer()/100)+"%");note(("JOB board score "+s.dump()+"\n").c_str());}
                    rows.push_back(std::to_string(place)+". "+routeJson(row.get("name").string())+" "+mod::route::clock(uint64_t(std::max<int64_t>(0,row.get("ms").integer())))+" "+row.get("verdict").string()+score);}
                for(auto& row:v.get("ladder").items()){++place;const auto wins=row.get("wins").integer();   // a points match: who won most
                    const std::string line=std::to_string(row.get("place").integer())+". "+routeJson(row.get("name").string())+" "+std::to_string(wins)+(wins==1?" win":" wins")+" of "+std::to_string(row.get("played").integer())+", best "+std::to_string(row.get("best").integer())+" points";
                    note(("JOB ladder "+line+"\n").c_str());rows.push_back(line);}
                if(!place)note("JOB board: empty\n");
                if(jobBoard)jobBoard->scores(tag.substr(6),rows);continue;}
            if(tag=="like"){note(("JOB liked: "+ans.body+"\n").c_str());jobSay("Liked.");continue;}
            if(tag=="publish"){note(("JOB published "+v.get("id").string()+" v"+std::to_string(v.get("version").integer())+" digest "+v.get("digest").string()+"\n").c_str());
                jobSay("Published: "+v.get("id").string()+".");continue;}
        }
    }
    void Runtime::jobSignalsOut(uint64_t now){
    // Out to the relay, in order; what the client holds back (its rate) waits for the next tick.
        {auto& g=*jobGlue;size_t n=0;const auto& q=g.signals();
         if(!crowd)n=q.size();
#ifdef MOD_MUTANT_JOB_SIGNALS
         else n=q.size();   // the mutant: nothing of the job reaches the relay
#endif
#ifndef MOD_MUTANT_JOB_SIGNALS
         else{for(auto& x:q){if(!crowd->client().signal(x.kind,x.serial,x.target,jobHere,now))break;++n;}}
#endif
         g.sent(n);}
    }
    void Runtime::jobReports(uint64_t now){
        if(!jobWorker)return;
        auto& g=*jobGlue;
        auto t=jobReports_.tick(g.runner(),g.serial(),g.takeOwn(),[&g]{return g.trackText();},now,g.scoreJson());
        for(auto& n:t.notes)note(n.c_str());
        if(t.post)jobWorker->post(*t.post);
        if(t.verdict)g.verdict(*t.verdict);
    }
    std::string Runtime::jobShove(uint64_t now,bool battery){
        if(!cache.available||cache.gated||inEvent)return "not in the world";
        std::vector<mod::hostile::Rival> rivals;for(auto& o:othersShown)rivals.push_back({o.id,o.render.state.position,o.visible});
        const mod::jobs::Point here{cache.local.position[0],cache.local.position[1],cache.local.position[2]};
        return jobGlue->shove(here,rivals,now,battery);}
    void Runtime::jobHits(){
        for(auto& h:jobGlue->takeHits()){
            auto anchor=anchorNow();
            mod::testmode::Gate gate;gate.gameThread=true;gate.porterReadable=anchor.entity&&anchor.pose.available;gate.inEvent=inEvent;
            if(porterVitals)gate.vitals=porterVitals(anchor.entity);
            const char* why=mod::testmode::refusal(gate);if(*why){jobGlue->missed(h,why);continue;}
            const uint64_t status=testBlock?testBlock(anchor.entity):0;
            auto effect=mod::hostile::applyDrain(anchor.entity,status,h.battery,[this](uint64_t at,void* out,size_t n){return sampler&&sampler->read(at,out,n);},testWritable,testPoke);
            if(!effect.refused.empty()){jobGlue->missed(h,effect.refused);continue;}
            jobGlue->landed(h,effect.before,effect.after);}}
    void Runtime::jobPostLines(uint64_t now){
        // A trigger may place hundreds of things: their lines go to the inbox as it empties, in order, with room left for
        // the menu's. A line the inbox never takes (too long, bad) is refused at once.
        for(auto& p:jobGlue->takePosts())jobPosts.push_back(std::move(p));
        while(!jobPosts.empty()&&commandInbox.size()+8<mod::commands::MaxQueued){
            const auto p=std::move(jobPosts.front());jobPosts.pop_front();
            // A convoy member's boss trap (jobrunner.h "Traps in a convoy"): its cleanup ends the copy this game shows as a
            // visitor, never a fight of its own.
#ifndef MOD_MUTANT_JOB_VISIT_UNGATED
            if(p.visit&&!fightVisiting()){note(("JOB not posted: "+p.file+" "+p.text+" (this game shows no convoy member's fight)\n").c_str());continue;}
#endif
            auto line=mod::commands::line(p.text,mod::runStamp());
            if(commandInbox.post(p.file,line,now))note(("JOB posted "+p.file+" "+p.text+"\n").c_str());
            else{note(("JOB not posted (the inbox is full or the line bad): "+p.file+" "+p.text+"\n").c_str());jobGlue->postRefused(p,"the game was busy");}}}
    void Runtime::tickJobs(uint64_t now){
        if(!jobGlue)return;
        auto& g=*jobGlue;
        if(commandWaiting(jobCommand)){
            const std::string text=takeCommand(jobCommand,"job");
            std::istringstream in(text);std::vector<std::string> w;for(std::string x;in>>x;)w.push_back(x);
            if(w.size()<2||w.back()!=mod::runStamp())note("JOB ignored command for another process\n");
            else if(w[0]=="load"&&(w.size()==3||w.size()==4))jobLoad(w[1],w.size()==4?w[2]:std::string());
            else if(w[0]=="go"&&w.size()==2){auto no=g.go(now,crowd&&crowd->client().online());if(!no.empty()){note(("JOB not started together: "+no+"\n").c_str());jobSay("Not started: "+no+".");}}
            else if(w[0]=="edit"&&w.size()>=3){if(auto e=mod::commands::arguments(text,"edit",mod::runStamp()))strandboxEdit(*e,now);}
            else if(w[0]=="abandon"&&w.size()==2)g.abandon("stopped by the player",now);
            else if((w[0]=="shove"||w[0]=="battery")&&w.size()==2){auto no=jobShove(now,w[0]=="battery");note(("JOB hostile "+w[0]+(no.empty()?" asked\n":" not sent: "+no+"\n")).c_str());if(!no.empty())jobSay("No "+w[0]+": "+no+".");}
            else if(w[0]=="unload"&&w.size()==2){g.abandon("unloaded",now);g.unload();note("JOB unloaded\n");}
            else if(w[0]=="story"&&(w.size()==3||w.size()==4))jobStory(w[1],w.size()==4?w[2]:std::string());
            else if(w[0]=="page"&&(w.size()==3||w.size()==4))jobBoardCommand(w,now);
            else if(w[0]=="find"&&w.size()>=3){auto no=finderCommand(w,now);if(!no.empty())note(("FINDER "+no+"\n").c_str());}
            else if((w[0]=="fetch"&&(w.size()==3||w.size()==4))||((w[0]=="list"||w[0]=="board"||w[0]=="like")&&w.size()==2)||(w[0]=="board"&&w.size()==4)||(w[0]=="like"&&w.size()==3)||(w[0]=="publish"&&w.size()==3)){
                auto no=jobServerCommand(w);note(no.empty()?("JOB server "+w[0]+" asked\n").c_str():("JOB server "+w[0]+" not asked: "+no+"\n").c_str());if(!no.empty())jobSay("Not asked: "+no+".");}
            else note("JOB unknown command\n");}
        jobServerAnswers(now);
        if(!g.loaded()){
            finderSignals(takeGroupSignals(SignalQueue::Jobs),now);
            jobSignalsOut(now);   // that he left
            arena->arenaWanted={};arena->arenaNews.clear();   // nothing wanted: the arena drivers give back what they hold
            jobPostLines(now);   // a job unloaded mid-run (puppet.job unload, a stopped dry run): its traps' cleanup lines
            for(auto& l:g.takeLog())note(l.c_str());
            for(auto& l:g.takeLines())jobSay(l);
            jobMarksNow.clear();jobTelop(now,std::u16string());jobReports(now);return;}   // an unloaded run's report ends as abandoned
        // The convoy's signals (and the start together's answer).
        const auto news=takeGroupSignals(SignalQueue::Jobs);finderSignals(news,now);
        for(auto& n:news){mod::jobrunner::SignalIn in;in.source=n.source;in.name=n.name;in.kind=n.kind;in.serial=n.serial;in.target=n.target;g.signal(in,now);}
        jobHits();
        if(config.hostileKey&&hostileEdge.pressed(cache.available&&!cache.gated&&!inEvent&&keyFree(config.hostileKey)&&modKey(config.hostileKey),now)){
            auto no=jobShove(now);note(no.empty()?"JOB hostile shove (key)\n":("JOB hostile shove not sent: "+no+"\n").c_str());if(!no.empty())jobSay("No shove: "+no+".");}
        // One sample: presence axes (y up), as route challenges.
        mod::jobs::Sample s;s.ms=now;s.at={cache.local.position[0],cache.local.position[1],cache.local.position[2]};
        s.vehicle=(cache.local.flags&(ds::Vehicle|ds::Passenger))!=0&&!beastSits();   // (a monster is none)
        // On bare ground: nothing but the land itself is under him, or under what he drives, and he touches it.
        if(g.runner()&&g.runner()->job().tar.ground&&anchorNow().pose.available){const auto me=anchorNow().pose.position;const auto at=s.vehicle&&localVehicle.entity&&localVehicle.at+1500>now?localVehicle.position:me;const double near=s.vehicle?1.6:.45;
            if(const auto ray=rays())if(const auto hits=ray({at[0],at[1],at[2]+.6},{at[0],at[1],at[2]-near},mod::groundz::WalkLayer)){double land=-1e9,other=-1e9;for(auto& h:*hits)if(!s.vehicle||h.at[2]<at[2]-.2||h.layer==mod::groundz::LandLayer)(h.layer==mod::groundz::LandLayer?land:other)=std::max(h.layer==mod::groundz::LandLayer?land:other,double(h.at[2]));s.bare=land>-1e8&&land>=other-.02;}}   // (what is over its floor is the vehicle itself)
        const auto facts=jobFacts();s.inWorld=facts.inWorld;
        if(g.runner()&&g.runner()->state()!=mod::jobs::State::Loaded){s.cases=routeCases(now);if(mod::jobs::ownCargo(g.runner()->job())||mod::jobs::givenOf(g.runner()->job()))s.cargo=jobCargo?*jobCargo:std::vector<mod::jobs::Sample::Piece>{};}
        s.vitals=!vitalsSeen.known?mod::jobs::Vitals::Unknown:vitalsSeen.caught?mod::jobs::Vitals::Caught:vitalsSeen.dead?mod::jobs::Vitals::Dead:mod::jobs::Vitals::Ok;
#ifdef MOD_FAKE_NETWORK
        if(fakeVitalsSet)s.vitals=fakeVitals.caught?mod::jobs::Vitals::Caught:fakeVitals.dead?mod::jobs::Vitals::Dead:mod::jobs::Vitals::Ok;
        s.flagsKnown=fakeJobFlagsKnown.load();s.flags=fakeJobFlags.load();
        if(s.flagsKnown&&(s.flags&mod::jobs::FlagPrivateRoom))s.inWorld=false;
#else
        if(sampler){auto u=mod::ui::read(*sampler,sampler->base,cache.available);s.flagsKnown=u.flagsKnown;s.flags=u.flags;}
#endif
        s.out=jobBack.left(now)>0;
        {std::map<uint64_t,mod::jobs::Point> at;for(auto& o:othersShown){const auto& p=o.render.state.position;at[o.id]={p[0],p[1],p[2]};}g.others(std::move(at));}   // enemies that come to who set them off (option near)
        for(auto& n:spawnNews)g.spawnResult(n.verb,n.refused,n.key);spawnNews.clear();
        // The titan and whale trap driver's news for the fights it was asked for.
        for(auto& n:arena->arenaNews){using K=mod::bosstrap::News::Kind;   // a load refused for a wanted fight carries its serial (tickArenaTrap)
            if(n.kind==K::Fighting)g.arenaFight(n.serial,true,"");
            else if(n.kind==K::SpawnRefused||n.kind==K::LoadRefused)g.arenaFight(n.serial,false,n.why);
            else if(n.kind==K::WorldChanged&&n.serial)g.arenaFight(n.serial,false,n.why);}
        arena->arenaNews.clear();
        // A story job's standard order: the order's record and its cases, once a second while the run needs them.
        if(const uint64_t id=g.storyOrder();id&&now>=jobOrderAt+1000){jobOrderAt=now;
#ifdef MOD_FAKE_NETWORK
            auto orders=fakeOrders;auto units=fakeUnits;
#else
            std::vector<mod::orders::Order> orders;std::vector<mod::orders::Unit> units;
            if(sampler){orders=orderSnap.orders(*sampler,sampler->base,now);if(!orders.empty())units=orderSnap.units(*sampler,sampler->base,now);}
#endif
            if(!orders.empty()){mod::jobrunner::OrderSeen o;
                for(auto& x:orders)if(x.id==id){o.found=true;o.state=x.state;o.result=x.result;o.detail=x.detail;}
                for(auto& u:units)if(u.mission==id&&!u.extra){++o.units;if(u.state==mod::orders::Delivered)++o.delivered;}
                g.orderSeen(o,now);}}
        // A titan or whale trap's own fight (bosstrap.h): its record active and the boss's life (bossstate.h), by the
        // fight's actor id, twice a second; nothing of it while the driver has made no fight in this world.
        // Spawn traps (format 3): each trigger's groups in the registry, by its trap's tag; cleared once all are beaten,
        // gone once given back by their lifetime; a convoy trap's boss members' life (trapsync, read twice a second).
        // Despawned: every group of it given back here by a despawn (`despawn tag K`, `despawn KEY|all`, the Strandbox's
        // despawn now; trapsync TrapDespawned: the convoy's copies go too).
        {std::map<unsigned,bool> all,gone,despawned;std::map<unsigned,unsigned> fallen;
         for(const auto& [t,key]:g.spawnTraps()){const auto st=spawnReg.trapState(mod::spawnreg::ownerOfTag(key));
             fallen[t]+=st.fallen;auto it=all.find(t);all[t]=(it==all.end()?true:it->second)&&st.cleared();
             auto jt=gone.find(t);gone[t]=(jt==gone.end()?true:jt->second)&&st.gone();
             auto dt=despawned.find(t);despawned[t]=(dt==despawned.end()?true:dt->second)&&st.despawnedAll();}
         for(const auto& [t,c]:all){s.spawns[t].cleared=c;s.spawns[t].gone=gone[t];s.spawns[t].despawned=despawned[t];s.spawns[t].fallen=fallen[t];}
         if(now>=trapLivesAt){trapLivesAt=now+500;trapLives.clear();
             for(const auto& [t,key]:g.spawnTraps())for(auto m:spawnReg.bossMembers(mod::spawnreg::ownerOfTag(key)))trapLives[t].push_back(bossLifeOf(uint32_t(m)));}
         for(const auto& [t,v]:trapLives)s.spawns[t].lives=v;}
        // Each driver's fight by its own id (several traps at once: Sample::arenas by the trap's trigger and boss).
        if(g.runner()&&g.runner()->trapArena()){
#ifdef MOD_FAKE_NETWORK
            for(size_t i=0;i<arena->arenaTraps.size();++i){auto& seen=arena->jobArenaSeen[i];seen={};
                if(arena->arenaTraps[i].fightMine()){seen.fight=arena->fakeArenas[i].fight;seen.life=arena->fakeArenas[i].life;}else seen.fight=false;}
#else
            if(sampler&&now>=jobFightAt+500){jobFightAt=now;
                std::optional<mod::bossstate::Snapshot> snap;bool known=true;
                try{snap=mod::bossstate::read(censusNow().units(*sampler),anchorNow().entity);known=snap->recordsKnown;}catch(const std::exception&){known=false;}
                for(size_t i=0;i<arena->arenaTraps.size();++i){auto& seen=arena->jobArenaSeen[i];seen={};seen.fight=false;
                    const uint32_t id=arena->arenaTraps[i].fightMine()?arenaFightId(i):mod::spawners::NoActor;
                    if(id==mod::spawners::NoActor)continue;
                    if(!known||!snap){seen.fight.reset();continue;}
                    for(const auto& r:snap->records)if(r.active&&(r.id&mod::bossstate::NoActor)==id)seen.fight=true;
                    for(const auto& a:snap->actors)if((a.id&mod::bossstate::NoActor)==id&&a.life&&a.life->full>0)seen.life=a.life->current/a.life->full*100.f;}}
            for(size_t i=0;i<arena->arenaTraps.size();++i){
                const uint32_t id=arena->arenaTraps[i].fightMine()?arenaFightId(i):mod::spawners::NoActor;
                arena->jobArenaSeen[i].outcome=catchOutcomeOf(id,now);}
#endif
            for(size_t i=0;i<arena->arenaTraps.size();++i)if(arena->arenaWanted[i].fight)
                s.arenas[mod::jobs::arenaKey(arena->arenaWanted[i].trigger,arena->arenaWanted[i].boss)]=arena->jobArenaSeen[i];
            s.fight=false;s.bossLife.reset();s.fightOutcome=mod::jobs::CatchOutcome::Unknown;   // one trap (no entry of its own): the first fight of a driver's, as before
            for(size_t i=0;i<arena->arenaTraps.size();++i)if(arena->arenaTraps[i].fightMine()){s.fight=arena->jobArenaSeen[i].fight;s.bossLife=arena->jobArenaSeen[i].life;s.fightOutcome=arena->jobArenaSeen[i].outcome;break;}
        }
        // A boss trap's catcher fight (spawners.h readFight), twice a second while one is awaited or runs.
        else if(g.runner()&&g.runner()->trapWatched()){
#ifdef MOD_FAKE_NETWORK
            if(fakeJobFight>=0)s.fight=fakeJobFight!=0;
#else
            if(sampler&&now>=jobFightAt+500){jobFightAt=now;try{jobFight=mod::spawners::readFight(*sampler,sampler->base).active>0;}catch(const std::exception&){jobFight.reset();}}
            s.fight=jobFight;
            if(spawnMade.fight)s.fightOutcome=catchOutcomeOf(spawnMade.fight->id,now);
#endif
        }
        double bossOwn=0,bossTotal=0;bool bossKnown=false;
        if(fights){const auto& d=fights->damage();bossOwn+=d.own;bossTotal+=d.total;bossKnown|=d.known;}
        if(storyBoss){const auto& d=storyBoss->damage();bossOwn+=d.own;bossTotal+=d.total;bossKnown|=d.known;}
        g.bossTotals(bossOwn,bossTotal,bossKnown);
        const auto stateBefore=g.runner()?g.runner()->state():mod::jobs::State::Idle;
        g.tick(s,facts,now);
        {   // The run ended while the world is going (the boss won: the Game Over flag, the porter dead, a load): the arena
            // drivers must not take the end for a give-back in this world (bosstrap.h Want::lost).
            using St=mod::jobs::State;const auto after=g.runner()?g.runner()->state():St::Idle;
            const bool ended=after!=stateBefore&&(after==St::Failed||after==St::Finished||after==St::Abandoned);
            const bool going=(s.flagsKnown&&(s.flags&(mod::jobs::FlagGameOver|mod::ui::LoadingMask|mod::ui::bit(17)|mod::ui::bit(31+12))))||s.vitals==mod::jobs::Vitals::Dead;
#ifndef MOD_MUTANT_ARENA_LOST
            if(ended&&going){for(size_t i=0;i<arena->arenaTraps.size();++i)if(arena->arenaTraps[i].active())arena->arenaLost[i]=true;
                note("ARENATRAP the run ended in a Game Over or a load: the arena drivers wait for the world after it\n");}
#endif
        }
        arena->arenaWanted=g.arenaWants(s.at,double(config.jobArenaPreloadMetres));
        jobPostLines(now);
        jobHere={s.at.x,s.at.y,s.at.z};jobSignalsOut(now);
        jobReports(now);
        for(auto& l:g.takeLog())note(l.c_str());
        for(auto& l:g.takeLines())jobSay(l);
        // The next place and the job's own markers, drawn with the pings' set (tickHudMarkers).
        jobMarksNow.clear();
        for(auto& m:g.marks(now)){mod::hudmarkers::Mark k;k.x=float(m.at.x);k.y=float(m.at.z);k.z=float(m.at.y);   // game axes: z up
            const uint64_t h=common::fnv1a64(m.what,common::Fnv64ShortBasis);k.id=(uint64_t(0x4a42)<<48)|(h&0xffffffffffffull);jobMarksNow.push_back(k);}
        std::string text=cardsMatchShown()?std::string():g.telop(s.at,now);if(const unsigned left=jobBack.left(now);left&&!text.empty())text="Knocked out. Back in "+std::to_string(left)+".\n"+text;std::u16string wide;
        for(size_t at=0;at<text.size();){const size_t e=std::min(text.find('\n',at),text.size());if(at)wide+=u'\n';wide+=unicode::units(text.substr(at,e-at));at=e+1;}
        jobTelop(now,wide);
    }
    bool Runtime::jobHudReady(){
        if(jobHud)return true;
#ifndef MOD_FAKE_NETWORK
        if(jobHudTried||!sampler)return false;
        auto* sp=&*sampler;if(!jobHudJob.ready([sp]{return mod::help::nativeApi(*sp);}))return false;
        jobHudTried=true;
        try{jobHud=tongued(jobHudJob.job.get());}catch(const std::exception& e){note((std::string("JOB caption unavailable: ")+e.what()+"\n").c_str());return false;}
#else
        mod::help::Api a;a.show=[this](const std::u16string&,const std::u16string& b,const mod::help::Place&){fakeTelop=b;++fakeJobShows;return true;};a.hide=[this]{fakeTelop.clear();++fakeJobHides;};jobHud=a;
#endif
        return true;}
    void Runtime::jobTelop(uint64_t now,const std::u16string& text){
        const bool busy=(debugPanel&&debugPanel->isOpen())||(editor&&editor->shown())||(jobBoard&&jobBoard->shown())||(chatBox&&chatBox->typing())||(helpPage&&helpPage->shown())||(roster&&roster->shown());
        if(!jobHud&&!text.empty()&&!busy&&!jobHudReady())return;
        const std::string same(reinterpret_cast<const char*>(text.data()),text.size()*sizeof(char16_t));   // only compared
        auto step=jobCaption.tick(same,busy,now);
        if(!jobHud)return;
        // The game drops its queue of telops at once on a hide (help.h): before ours is shown again, and before it takes
        // the telop from Strandbox's caption (one owner, jobrunner.h Telop).
        using W=mod::jobrunner::Telop::Who;
        if(step.show){const bool other=telopOwner.show(W::Job);if(step.hide||other)jobHud->hide();
            mod::help::Place place;place.y=760;if(!jobHud->show(u"Job",text,place))jobCaption.tick(std::string(),false,now);}
        else if(step.hide&&telopOwner.hide(W::Job))jobHud->hide();
    }
    mod::jobeditor::Here Runtime::editorHere() const {
        mod::jobeditor::Here h;h.known=cache.available&&!cache.gated;h.at={cache.local.position[0],cache.local.position[1],cache.local.position[2]};   // presence axes
        h.settled=editorSettled;h.region=gameArea<=1000?gameArea:0;return h;}
    void Runtime::strandboxStart(){
#ifndef MOD_MUTANT_STRANDBOX_UNGATED
        if(!config.strandbox||!jobGlue)return;
#else
        if(!jobGlue)return;   // the mutant: the editor whatever the config says
#endif
        editor=std::make_unique<mod::jobeditor::Editor>([this](const std::string& l){return commandInbox.post("puppet.job",mod::commands::line(l,mod::runStamp()),mod::nowMs());});
#ifndef MOD_FAKE_NETWORK
        editorKeys=mod::chat::nativeKeyboard();
#else
        editorKeys.take=[]{return true;};editorKeys.give=[]{};editorKeys.presses=[]{return std::vector<mod::chat::Press>{};};
#endif
        note(("STRANDBOX on: "+std::string(mod::debugmenu::enabled(config)?"F7 -> Strandbox":"no debug menu")+(config.strandboxKey?", its key "+std::to_string(config.strandboxKey):std::string())+(config.jobToken.empty()?"; publishing needs the job token":"")+"\n").c_str());}
    std::vector<std::string> Runtime::strandboxDrafts(){
        std::vector<std::string> v;if(modFolder.empty())return v;std::error_code ec;
        for(auto& e:std::filesystem::directory_iterator(modFolder/"jobs",ec)){const auto n=e.path().filename().string();const std::string tail=".dsjob.json";
            if(n.size()>tail.size()&&n.compare(n.size()-tail.size(),tail.size(),tail)==0)v.push_back(n.substr(0,n.size()-tail.size()));}
        std::sort(v.begin(),v.end());return v;}
    // The old file or the new one, whatever happens in between (common/fileio.h).
    bool Runtime::jobsWrite(const std::string& name,const std::string& text){
        if(modFolder.empty())return false;
        auto dir=modFolder/"jobs";std::error_code ec;std::filesystem::create_directories(dir,ec);std::string why;
        if(common::replaceFile(dir/name,text,why))return true;
        note(("JOBS file "+name+" not written: "+why+"\n").c_str());return false;
    }
    std::string Runtime::strandboxFile(const std::string& base,uint64_t draft){
        const auto dir=modFolder/"jobs";
        editorFile=mod::jobeditor::saveName(base,editorFileOf==draft?editorFile:std::string(),[&](const std::string& f){
            std::error_code ec;return std::filesystem::exists(dir/(f+".dsjob.json"),ec);});
        editorFileOf=draft;return editorFile;
    }
    // On a thread of its own: the write waits for the disk (and for a virus scanner), which would hold up a frame.
    void Runtime::strandboxAutosave(uint64_t now){
        if(editorKept.valid()){
            if(editorKept.wait_for(std::chrono::seconds(0))!=std::future_status::ready)return;
            if(const auto why=editorKept.get();!why.empty()){note(("STRANDBOX draft not kept: "+why+"\n").c_str());editor->note("your draft could not be kept on the disk: save it (Share)");}}
        if(modFolder.empty())return;
        auto kept=editor->autosave(now);if(!kept)return;
        const std::string tail=".dsjob.json";const auto dir=modFolder/"jobs",file=dir/(mod::jobeditor::Autosave+tail),before=dir/(mod::jobeditor::AutosavePrevious+tail);
        editorKept=std::async(std::launch::async,[dir,file,before,k=std::move(*kept)]()->std::string{
            try{std::error_code ec;std::filesystem::create_directories(dir,ec);std::string why;
                if(k.first&&std::filesystem::exists(file,ec)){std::filesystem::rename(file,before,ec);if(ec)return "the draft before it could not be moved: "+ec.message();}
                return common::replaceFile(file,k.text+"\n",why)?std::string():why.empty()?"unknown error":why;}
            catch(const std::exception& e){return e.what();}});
    }
    bool Runtime::clipboardSet(const std::string& text){
#ifdef _WIN32
        if(!OpenClipboard(nullptr))return false;
        EmptyClipboard();HGLOBAL g=GlobalAlloc(GMEM_MOVEABLE,text.size()+1);bool ok=false;
        if(g){if(void* p=GlobalLock(g)){std::memcpy(p,text.c_str(),text.size()+1);GlobalUnlock(g);ok=SetClipboardData(CF_TEXT,g)!=nullptr;}if(!ok)GlobalFree(g);}
        CloseClipboard();return ok;
#else
        clipboardText=text;return true;
#endif
    }
    std::string Runtime::clipboardGet(){
#ifdef _WIN32
        if(!OpenClipboard(nullptr))return {};
        std::string out;if(HANDLE h=GetClipboardData(CF_TEXT))if(auto* p=static_cast<const char*>(GlobalLock(h))){out.assign(p,strnlen(p,mod::jobs::BytesMax*2));GlobalUnlock(h);}
        CloseClipboard();return out;
#else
        return clipboardText;
#endif
    }
    void Runtime::strandboxSay(const std::string& line){
        if(editor)editor->note(line);
        note(("STRANDBOX "+line+"\n").c_str());
        if(flyEditing&&!line.empty()){flySay=common::tongue::say(line);if(static_cast<unsigned char>(flySay[0])<0x80)flySay[0]=char(std::toupper(static_cast<unsigned char>(flySay[0])));flyGood=line.rfind("not ",0)!=0&&line.rfind("refused",0)!=0&&line.rfind("the server said no",0)!=0;flySaidAt=mod::nowMs();flySayUntil=flySaidAt+8000;}   // from the air there is no other place for it
    }
    void Runtime::strandboxShow(){
        if(!editor)return;
        editor->drafts(strandboxDrafts());if(flyEditing)return;   // the air has its own screens
        editor->show();
        if(debugPanel&&debugPanel->isOpen())debugPanel->close();}
    void Runtime::strandboxEdit(const std::string& line,uint64_t now){
        if(!editor){note("STRANDBOX refused: strandbox is off\n");return;}
        if(line.rfind("open last",0)==0)editor->drafts(strandboxDrafts());   // the draft kept on the disk opens again in a new game
        auto r=editor->apply(line,editorHere(),now);
        note(("STRANDBOX "+routeJson(line.substr(0,60))+": "+routeJson(r.line)+"\n").c_str());
        if(!r.ok){if(flyEditing)strandboxSay("not done: "+r.line);return;}
        using E=mod::jobeditor::Effect;
        // Closed, begun anew or another one opened while this one was being tried: the try is over with it (live pth2: it went on, and no later one began).
        if(editorDry&&!editor->dryRun()&&r.effect!=E::Back&&r.effect!=E::DryRun){jobGlue->abandon("the draft was put away",now);jobGlue->unload();editorDry=editorTrial=false;editorDryEnd=0;note("STRANDBOX dry run stopped\n");}
        switch(r.effect){
        case E::Show:strandboxShow();break;
        case E::Save:{const auto file=strandboxFile(r.file,r.draft);if(jobsWrite(file+".dsjob.json",r.text+"\n"))editor->note("written: jobs/"+file+".dsjob.json");else strandboxSay("not written: the jobs folder is unavailable");editor->drafts(strandboxDrafts());break;}
        case E::Copy:{const bool clip=clipboardSet(r.text);const bool file=jobsWrite(r.file,r.text+"\n");
            note(("STRANDBOX copied "+r.text+"\n").c_str());if(!clip)strandboxSay("not copied: the clipboard is in use, try again");editor->note(std::string(clip?"on the clipboard":"not on the clipboard")+(file?", and in jobs/"+r.file:""));break;}
        case E::Publish:{
            jobsWrite(strandboxFile(r.file,r.draft)+".dsjob.json",r.text+"\n");editor->drafts(strandboxDrafts());
            if(!jobWorker){strandboxSay("not published: publishing needs the job token (job_token) and online_server");break;}
            if(jobPolicy&&jobPolicy->jobs=="nobody"){strandboxSay("not published: this server takes no jobs (its policy)");break;}
            auto j=mod::jobs::parse(r.text);if(!j){strandboxSay("not published: the draft could not be read back");break;}
            // Tagged with the draft it is for: the answer names that draft, not whatever is open when it comes back.
            jobWorker->post({"publish-sb:"+std::to_string(r.draft),"POST",api::JobPublish,"{\"job\":"+::json::quote(mod::jobs::encodePaste(*j))+"}"});break;}
        case E::DryRun:{
            std::string why,dryMode;const auto facts=jobFacts();   // as its maker wants it played; hostile only where that is allowed, else its next mode
            for(auto m:editor->draft().modes)if(m!=mod::jobs::Mode::Hostile||facts.hostile){dryMode=mod::jobs::modeName(m);break;}
            if(const auto* x=jobGlue->runner();x&&(x->state()==mod::jobs::State::Running||x->state()==mod::jobs::State::Suspended||x->state()==mod::jobs::State::Held))why="a job is under way";
            else if(!jobGlue->load([&]{auto j=editorTrial?mod::jobs::parse(r.text):std::nullopt;if(!j)return r.text;j->id=editorTrialId;return mod::jobs::canonical(*j);}(),dryMode,facts,&why)){}   // under the id the others fetch: the id is part of the digest
            else{editorDry=true;editorDryEnd=0;if(!editorTrial)jobGlue->markDry();   // tried with others: a job like any other, which they join and he starts
                if(!editorTrial&&editor->dryUnhurt()&&!godmode.isOn()&&godReady()){const auto why=godmode.on(*sampler,anchorNow().entity,godGate(true),*godApi);dryGod=godmode.isOn();note(("STRANDBOX unhurt: "+(dryGod?std::string("yes"):why)+"\n").c_str());}
               for(auto& l:jobGlue->takeLog())note(l.c_str());for(auto& l:jobGlue->takeLines())jobSay(l);break;}
            editorTrial=false;editor->dryRunOver("not started: "+why);note(("STRANDBOX not started: "+why+"\n").c_str());break;}
        case E::Back:
            if(editorDry){jobGlue->abandon("dry run stopped",now);jobGlue->unload();editorDry=editorTrial=false;editorDryEnd=0;note("STRANDBOX dry run stopped\n");}
            strandboxShow();break;
        case E::Goto:{
            const auto at=editor->draft().start.at;
            if(!config.testMode.on||!commandReady("puppet.ride").empty()){strandboxSay("refused: going to the start is a test-mode command (test_mode, puppet_probe)");break;}
            char b[96];std::snprintf(b,sizeof b,"goto %.1f %.1f %.1f",at.x,at.z,at.y);   // the game's axes: z up
            strandboxSay(commandInbox.post("puppet.ride",mod::commands::line(b,mod::runStamp()),now)?"to the start":"refused: the command queue is full");break;}
        case E::OpenFile:{
            auto file=modFolder/"jobs"/(r.file+".dsjob.json");std::error_code ec;std::string why;
            if(modFolder.empty()||!std::filesystem::is_regular_file(file,ec)||std::filesystem::file_size(file,ec)>mod::jobs::BytesMax)strandboxSay("not opened: no file jobs/"+r.file+".dsjob.json");
            else if(!editor->load(readConfig(file,mod::jobs::BytesMax),&why))strandboxSay("not opened: "+why);
            else{if(r.file.rfind("draft-",0)==0){editorFile=r.file;editorFileOf=editor->draftSerial();}
                strandboxSay(r.file==mod::jobeditor::Autosave?"opened "+editor->draft().name+", as you left it":"opened jobs/"+r.file+".dsjob.json");strandboxShow();}
            break;}
        case E::OpenServer:
            if(!jobWorker){strandboxSay("not opened: a server job needs the job token (job_token) and online_server");break;}
            if(!mod::jobclient::serverId(r.text)){strandboxSay("not opened: "+r.text+" is not a server job id");break;}
            jobWorker->post({"edit-fetch","GET",std::string(api::Job)+"?id="+r.text,""});break;
        case E::OpenPaste:{
            std::string t=clipboardGet(),why;while(!t.empty()&&(t.back()=='\n'||t.back()=='\r'||t.back()==' '))t.pop_back();
            if(t.rfind("DSJ1-",0)!=0&&t.rfind("DSR1-",0)!=0)strandboxSay("not opened: the clipboard holds no DSJ1 string");
            else if(!editor->load(t,&why))strandboxSay("not opened: "+why);
            else{strandboxSay("opened "+editor->draft().name+" from the clipboard");strandboxShow();}
            break;}
        default:break;}
    }
    void Runtime::strandboxAnswer(const std::string& tag,const mod::jobclient::Answer& ans){
        if(!editor)return;
        if(ans.status!=200){strandboxSay("the server said no: "+(ans.status?std::to_string(ans.status)+" "+mod::jobclient::errorOf(ans.body):std::string("no answer")));return;}
        if(tag=="edit-fetch"){std::string why;auto got=mod::jobclient::jobOf(ans.body,&why);
            if(!got||!editor->load(got->job,&why)){strandboxSay("not opened: "+why);return;}
            strandboxSay("opened "+editor->draft().name+" from the server");strandboxShow();return;}
        json::Value v;try{v=json::parse(ans.body);}catch(const std::exception&){strandboxSay("the server's answer is not JSON");return;}
        const std::string id=v.get("id").string();const auto version=unsigned(v.get("version").integer());
        uint64_t draft=0;try{draft=std::stoull(tag.substr(tag.find(':')+1));}catch(const std::exception&){}
        editor->published(id,version,draft);
        note(("JOB published "+id+" v"+std::to_string(version)+" digest "+v.get("digest").string()+" (Strandbox)\n").c_str());
        if(config.jobLinks&&clipboardSet(mod::finder::linkOf(id,editor->draft().name))){strandboxSay("published. Its link is copied: paste it anywhere, and it opens this job");jobSay("Published. The link is copied: paste it to your friends.");}
        else{strandboxSay("published: everyone on this server can find it and play it");jobSay("Published: "+id+".");}
        finderListAt=0;
    }
    bool Runtime::strandboxToggle(){
        if(!editor||!editor->active()||editorDry)return false;
        if(editor->shown())editor->hide();else strandboxShow();
        return true;}
    void Runtime::strandboxKey(mod::jobeditor::Key k,uint64_t now){if(editor&&editor->shown())editor->key(k,editorHere(),now);}
    void Runtime::tickStrandbox(uint64_t now){
        if(cache.available&&!cache.gated)editorHeight.feed({cache.local.position[0],cache.local.position[1],cache.local.position[2]},now);
        editorSettled=editorHeight.settled(now);
        if(!editor)return;
        if(dryGod&&!editorDry){dryGod=false;note(("STRANDBOX unhurt over: "+(godmode.isOn()&&godApi?godmode.off(*sampler,*godApi,"the test is over"):std::string("already off"))+"\n").c_str());}   // however the test ended
        const auto here=editorHere();
        // Its own key (F6 by default): shown <-> hidden, or the last draft (a new one when there is none). It needs no
        // debug menu: a player with Strandbox but neither test mode nor debug_menu opens it with this key alone.
#ifndef MOD_MUTANT_STRANDBOX_KEY_MENU
        const bool keyOn=config.strandboxKey!=0;
#else
        const bool keyOn=config.strandboxKey!=0&&mod::debugmenu::enabled(config);   // the mutant: the key only beside the debug menu
#endif
        bool openKey=keyOn&&editorEdge.pressed(modKey(config.strandboxKey),now);   // read in flight too: the press that lands is not one that takes off
        // Both sticks of a controller pressed do the same, where they do not open the debug menu.
        if(keyOn&&!mod::debugmenu::enabled(config)&&!flyEditing&&!chatTyping.load()&&!spectatingNow.load()&&!menuOpenNow.load()){
            uint16_t pad=mod::debugmenu::nativePad();
            if(padShared.enabled.load(std::memory_order_acquire)){std::lock_guard<std::mutex> l(padShared.lock);mod::pad::Gamepad g;if(padShared.player.sample(mod::nowMs(),g))pad|=g.buttons;}
            openKey|=groupMenu&&!editor->shown()?std::exchange(sticksLong,false):mod::debugmenu::padChord(editorPad,pad);}   // with the group's menu on, a tap is that menu and Strandbox is a hold
        if(openKey&&!flyEditing){
            std::error_code ec;const bool kept=std::filesystem::exists(modFolder/"jobs"/(std::string(mod::jobeditor::Autosave)+".dsjob.json"),ec);
            const std::string open=editor->draft().name.empty()&&!kept?"new":"open last";
#ifndef MOD_FAKE_NETWORK
            // It leaves Sam's body, to build from the air (flyOpen); the pages of the menu are F7's.
            if(editorDry){editorDryEnd=now>9000?now-9000:1;note("STRANDBOX the player ended the dry run\n");}   // at once back to building
            else if(flyWish.waits())flyWish.again(now);
            // In the middle of a job with others: that job, to go on with it or to leave it. From the air whoever seeks would see where they hide, and
            // the enemies of whoever began it go by where he is.
            else if(finder&&amongOthers()){note("STRANDBOX not from the air: a job with others is under way\n");if(!finder->shown()&&!inEvent)finderDo(finder->press(finderRun(now),now),now);}
            else{if(!editor->active())strandboxEdit(open,now);flyWanted=editor->active();}
#else
            if(!strandboxToggle())strandboxEdit(open,now);   // the fake world has no camera: the menu
#endif
        }
        if(editor->shown()&&(!inWorldNow()||flyEditing||(chatBox&&chatBox->typing())||spectating())){editor->hide();note("STRANDBOX pages away: something else has the screen\n");}   // a game event, another caption, or he flies and builds there: hidden, or the buttons would be its too
        if(editor->recording())editor->sample(here,now);
        strandboxAutosave(now);
        // The dry run: back to the editor a few seconds after it ends.
        // The dry run at its start: its countdown here (alone and offline), as `puppet.job go` would ask.
        if(editorDry&&!editorTrial&&now>=editorGoAt+1000)if(const auto* r=jobGlue->runner();r&&r->state()==mod::jobs::State::Ready){
            editorGoAt=now;auto no=jobGlue->go(now,false);note(no.empty()?"STRANDBOX dry run: the countdown\n":("STRANDBOX dry run not started: "+no+"\n").c_str());}
        if(editorDry){const auto* r=jobGlue->runner();const auto st=r?r->state():mod::jobs::State::Idle;
            if(!r||editorDryEnd||st==mod::jobs::State::Finished||st==mod::jobs::State::Failed||st==mod::jobs::State::Abandoned){
                if(!editorDryEnd)editorDryEnd=now;
                if(now>=editorDryEnd+(editorTrial&&st!=mod::jobs::State::Abandoned&&r?9000:3000)){   // the others' result is worth a look
                    const std::string line=!r?"stopped":st==mod::jobs::State::Finished?"finished in "+mod::route::clock(r->result()):st==mod::jobs::State::Failed?"failed: "+r->reason():"abandoned";
                    note(("STRANDBOX dry run "+routeJson(line)+"\n").c_str());jobGlue->unload();editorDry=editorTrial=false;editorDryEnd=0;editor->dryRunOver(line);
#ifndef MOD_FAKE_NETWORK
                    if(flyResume)flyWanted=true;   // played from the air: back up to the same view
                    else
#endif
                    strandboxShow();
                }}}
        // Keys while shown: the keyboard (typing on a text row) and the pad's D-pad, A, B, LB, RB.
        const bool shown=editor->shown();
        if(shown&&!editorKeysTaken)editorKeysTaken=editorKeys.take();
        using K=mod::jobeditor::Key;
        if(editorKeysTaken)for(auto& p:editorKeys.presses()){
            using P=mod::chat::Press;
            switch(p.kind){case P::Char:editor->type(p.ch);break;
                case P::Up:strandboxKey(K::Up,now);break;case P::Down:strandboxKey(K::Down,now);break;case P::Left:strandboxKey(K::Left,now);break;case P::Right:strandboxKey(K::Right,now);break;
                case P::PageUp:strandboxKey(K::PageUp,now);break;case P::PageDown:strandboxKey(K::PageDown,now);break;case P::Enter:strandboxKey(K::Enter,now);break;
                case P::Escape:strandboxKey(K::Back,now);break;case P::Back:strandboxKey(editor->level()==3?K::Erase:K::Back,now);break;default:break;}}
        {uint16_t pad=mod::debugmenu::nativePad();
         if(padShared.enabled.load(std::memory_order_acquire)){std::lock_guard<std::mutex> l(padShared.lock);mod::pad::Gamepad g;if(padShared.player.sample(mod::nowMs(),g))pad|=g.buttons;}
         if(shown&&!mod::debugmenu::padChord(editorPad,pad))for(auto k:mod::debugmenu::padKeys(editorPad,pad)){
             using N=mod::debugmenu::Nav;
             strandboxKey(k==N::Up?K::Up:k==N::Down?K::Down:k==N::Left?K::Left:k==N::Right?K::Right:k==N::Enter?K::Enter:k==N::Back?K::Back:k==N::PageUp?K::PageUp:K::PageDown,now);}
         editorPad=pad;}
        if(!editor->shown()&&editorKeysTaken){editorKeysTaken=false;if(!(chatBox&&chatBox->typing()))editorKeys.give();}
        // The telop, paced as the job's caption (jobrunner.h Caption): hidden before each show, at most one show a second
        // and only on a change (live jb7: shows without hides piled up in the game's telop queue and crashed it).
        {std::string text;if(flyEditing)text=mod::overlay::drawing()?std::string():flyText();   // the caption only where the overlay cannot draw
         else if(editor->shown())text=editor->title()+"\n"+editor->body(here);
         const auto st=editorCaption.tick(text,false,now);
         if((st.hide||st.show)&&jobHudReady()){
             using W=mod::jobrunner::Telop::Who;
             if(st.show){const bool other=telopOwner.show(W::Editor);if(st.hide||other)jobHud->hide();   // the job's caption goes first
                 mod::help::Place place;place.x=140;place.y=120;const auto cut=text.find('\n');
                 if(!jobHud->show(mod::debugmenu::wide(text.substr(0,cut)),mod::debugmenu::wide(text.substr(cut+1)),place))editorCaption.tick(std::string(),false,now);}
             else if(st.hide&&telopOwner.hide(W::Editor))jobHud->hide();}
         editorUp=editorCaption.up();}
        // From the air: where the view meets the ground, so the player sees where a thing will go.
        const bool drawn=flyEditing&&mod::overlay::drawing();
        if(!drawn&&flyEditing&&flyReturn==FlyReturn::No&&flyAim.found&&jobMarksNow.size()<mod::hudmarkers::MaxMarks){
            mod::hudmarkers::Mark k;k.x=float(flyAim.at.x);k.y=float(flyAim.at.z);k.z=float(flyAim.at.y);k.id=(uint64_t(0x5342)<<48)|1;jobMarksNow.push_back(k);}
        // Its places on the HUD (tickJobs filled the job's own this tick), not during a dry run.
        if(editor->active()&&!editorDry&&!drawn)for(auto& m:editor->marks(flyEditing?mod::jobeditor::Here{true,flyAim.at,true}:here)){
            if(jobMarksNow.size()>=mod::hudmarkers::MaxMarks)break;
            mod::hudmarkers::Mark k;k.x=float(m.at.x);k.y=float(m.at.z);k.z=float(m.at.y);   // game axes: z up
            const uint64_t h=common::fnv1a64(m.what,common::Fnv64ShortBasis);k.id=(uint64_t(0x5342)<<48)|(h&0xffffffffffffull);jobMarksNow.push_back(k);}
    }
    void Runtime::jobBoardKey(mod::debugmenu::Nav k){
        if(!jobBoard)return;using N=mod::debugmenu::Nav;using B=mod::jobboard::Key;
        jobBoard->key(k==N::Up?B::Up:k==N::Down?B::Down:k==N::Left?B::Left:k==N::Right?B::Right:k==N::Enter?B::Enter:k==N::Back?B::Back:k==N::PageUp?B::PageUp:B::PageDown);}
    void Runtime::jobBoardOpen(){
        if(!jobBoard)return;
        if(!inWorldNow()){note("JOBBOARD not now: not in the world\n");return;}
        if(editor&&editor->shown())editor->hide();
        if(debugPanel&&debugPanel->isOpen())debugPanel->close();
        jobBoard->open(jobWorker!=nullptr);note("JOBBOARD open\n");}
    void Runtime::jobBoardCommand(const std::vector<std::string>& w,uint64_t){
        if(!jobBoard){note("JOBBOARD refused: jobs is off\n");return;}
        if(w[1]=="open"&&w.size()==3)jobBoardOpen();
        else if(w[1]=="close"&&w.size()==3){jobBoard->close();note("JOBBOARD closed\n");}
        else if(w[1]=="key"&&w.size()==4){
            static const std::map<std::string,mod::debugmenu::Nav> keys={{"up",mod::debugmenu::Nav::Up},{"down",mod::debugmenu::Nav::Down},{"left",mod::debugmenu::Nav::Left},{"right",mod::debugmenu::Nav::Right},
                {"enter",mod::debugmenu::Nav::Enter},{"back",mod::debugmenu::Nav::Back},{"pgup",mod::debugmenu::Nav::PageUp},{"pgdn",mod::debugmenu::Nav::PageDown}};
            auto k=keys.find(w[2]);if(k==keys.end()){note("JOBBOARD unknown key\n");return;}
            if(!jobBoard->shown()){note("JOBBOARD key ignored: the board is closed\n");return;}
            jobBoardKey(k->second);}
        else note("JOBBOARD unknown command\n");}
    void Runtime::tickJobBoard(uint64_t now){
        if(!jobBoard)return;
        if(config.jobBoardKey&&boardEdge.pressed(modKey(config.jobBoardKey),now)){if(jobBoard->shown())jobBoard->close();else jobBoardOpen();}
        if(jobBoard->shown()&&(!inWorldNow()||(chatBox&&chatBox->typing())||spectating()||(editor&&editor->shown())||(debugPanel&&debugPanel->isOpen())))jobBoard->close();
        const bool shown=jobBoard->shown();
        if(shown&&!boardKeysTaken)boardKeysTaken=boardKeys.take();
        using N=mod::debugmenu::Nav;
        if(boardKeysTaken)for(auto& p:boardKeys.presses()){
            using P=mod::chat::Press;
            switch(p.kind){case P::Up:jobBoardKey(N::Up);break;case P::Down:jobBoardKey(N::Down);break;case P::Left:jobBoardKey(N::Left);break;case P::Right:jobBoardKey(N::Right);break;
                case P::PageUp:jobBoardKey(N::PageUp);break;case P::PageDown:jobBoardKey(N::PageDown);break;case P::Enter:jobBoardKey(N::Enter);break;
                case P::Escape:case P::Back:jobBoardKey(N::Back);break;default:break;}}
        {uint16_t pad=mod::debugmenu::nativePad();
         if(padShared.enabled.load(std::memory_order_acquire)){std::lock_guard<std::mutex> l(padShared.lock);mod::pad::Gamepad g;if(padShared.player.sample(mod::nowMs(),g))pad|=g.buttons;}
         if(shown&&!mod::debugmenu::padChord(boardPad,pad))for(auto k:mod::debugmenu::padKeys(boardPad,pad))jobBoardKey(k);
         boardPad=pad;}
        if(!jobBoard->shown()&&boardKeysTaken){boardKeysTaken=false;if(!(chatBox&&chatBox->typing()))boardKeys.give();}
        // The telop, paced as the job's caption (jobrunner.h Caption: hidden before each show, at most one a second, only on a change).
        {std::string text;if(jobBoard->shown())text=jobBoard->title()+"\n"+jobBoard->body();
         const auto st=boardCaption.tick(text,false,now);
         if((st.hide||st.show)&&jobHudReady()){
             if(st.hide)jobHud->hide();
             if(st.show){mod::help::Place place;place.x=140;place.y=120;const auto cut=text.find('\n');
                 if(!jobHud->show(mod::debugmenu::wide(text.substr(0,cut)),mod::debugmenu::wide(text.substr(cut+1)),place))boardCaption.tick(std::string(),false,now);}}
         boardUp=boardCaption.up();}
    }
    std::string Runtime::jobBoardStatus() const {
        if(!jobBoard)return "{\"on\":false}";
        const auto& b=*jobBoard;auto sel=b.selected();
        std::vector<std::string> log(b.log().size()>4?b.log().end()-4:b.log().begin(),b.log().end());
        std::string l="[";for(size_t i=0;i<log.size();++i)l+=std::string(i?",":"")+"\""+routeJson(log[i])+"\"";l+="]";
        std::ostringstream o;
        o<<"{\"on\":true,\"shown\":"<<(b.shown()?"true":"false")<<",\"drawn\":"<<(boardUp?"true":"false")<<",\"source\":\""<<mod::jobboard::sourceName(b.source())<<"\",\"filter\":\""<<mod::jobboard::filterName(b.filter())<<"\""
         <<",\"level\":"<<b.level()<<",\"row\":"<<b.row()<<",\"selected\":\""<<(sel?routeJson(sel->id):std::string())<<"\",\"visible\":"<<b.visible().size()
         <<",\"community\":"<<b.communityRows()<<",\"story\":"<<b.storyRows()<<",\"server\":"<<(b.server()?"true":"false")<<",\"posts\":"<<b.posts()<<",\"refused\":"<<b.refused()<<",\"log\":"<<l<<"}";
        return o.str();}
    std::string Runtime::strandboxStatus() const {
        if(!editor)return "{\"on\":false}";
        const auto& e=*editor;const auto& j=e.draft();
        auto list=[](const std::vector<std::string>& v,size_t most){std::string s="[";for(size_t i=0;i<v.size()&&i<most;++i)s+=std::string(i?",":"")+"\""+routeJson(v[i])+"\"";return s+"]";};
        std::vector<std::string> log(e.log().size()>4?e.log().end()-4:e.log().begin(),e.log().end());
        std::string digest;if(e.valid())if(auto p=mod::jobs::parse(e.document()))digest=mod::jobs::digestHex(*p);
        std::ostringstream o;
        o<<"{\"on\":true,\"active\":"<<(e.active()?"true":"false")<<",\"shown\":"<<(e.shown()?"true":"false")<<",\"drawn\":"<<(editorUp?"true":"false")
         <<",\"level\":"<<e.level()<<",\"page\":\""<<mod::jobeditor::pageName(e.page())<<"\",\"row\":"<<e.row()
         <<",\"name\":\""<<routeJson(j.name)<<"\",\"id\":\""<<routeJson(j.id)<<"\",\"recording\":"<<(e.recording()?"true":"false")<<",\"samples\":"<<e.samples()
         <<",\"line_points\":"<<(j.line?j.line->decoded.size():0)<<",\"line_m\":"<<long(std::lround(j.line?mod::route::length(j.line->decoded):0.0))
         <<",\"checkpoints\":"<<j.checkpoints.size()<<",\"areas\":"<<j.areas.size()<<",\"triggers\":"<<j.triggers.size()<<",\"rules\":"<<j.restrictions.size()
         <<",\"polygons\":"<<std::count_if(j.areas.begin(),j.areas.end(),[](const mod::jobs::Area& x){return !x.circle;})<<",\"placing\":"<<(e.placing()?"true":"false")<<",\"corners\":"<<e.corners().size()<<",\"stages\":"<<j.stages.size()
         <<",\"managed\":"<<(e.managed()?"true":"false")<<",\"story\":"<<(j.story?"true":"false")
         <<",\"valid\":"<<(e.valid()?"true":"false")<<",\"errors\":"<<list(e.errors(),4)<<",\"digest\":\""<<digest<<"\",\"tier\":\""<<mod::jobs::tierName(mod::jobs::tier(j))<<"\""
         <<",\"dry_run\":"<<(editorDry?"true":"false")<<",\"edits\":"<<e.edits()<<",\"refused\":"<<e.refused()<<",\"marks\":"<<(e.active()?e.marks(editorHere()).size():0)<<",\"log\":"<<list(log,4)<<"}";
        return o.str();}
    bool Runtime::spectateWatch(uint64_t relayId,const std::string& name){
        if(!config.spectate||!spectator)return false;
        return spectator->watch(relayId,name);
    }
    void Runtime::spectateStop(const char* reason){
        if(spectator)spectator->stop(reason);
        spectatingNow.store(spectator&&spectator->active(),std::memory_order_relaxed);
    }
    bool Runtime::spectating() const {return spectator&&spectator->active();}
    bool Runtime::spectateCameraOverridden() const {return spectator&&spectator->cameraOverridden();}
    void Runtime::applySpectateFrame(){if(spectator&&spectator->active())spectator->frame();}
    void Runtime::tickHelp(uint64_t now){
        if(!config.helpPage)return;
#ifndef MOD_FAKE_NETWORK
        if(!helpPage&&!helpTried){
            auto* sp=&*sampler;if(!helpJob.ready([sp]{return mod::help::nativeApi(*sp);}))return;   // checked beside the game
            helpTried=true;
            mod::help::Api own;try{own=tongued(helpJob.job.get());}catch(const std::exception& e){note((std::string("HELP the game's caption is not there: ")+e.what()+"\n").c_str());}
            // A card of the overlay (mod_runtime_cards.cpp); the game's caption where the overlay cannot draw.
            mod::help::Api api;api.show=[this,own](const std::u16string& t,const std::u16string& b,const mod::help::Place& p){if(config.overlay&&mod::overlay::trouble().empty()){helpCard=true;cardsAt=0;return true;}return own.show&&own.show(t,b,p);};
            api.hide=[this,own]{if(helpCard){helpCard=false;cardsAt=0;}else if(own.hide)own.hide();};
            helpPage=std::make_unique<mod::help::Page>(std::move(api),[this](const std::string& row){note(row.c_str());});note("HELP on: hold the key page's key\n");}
#endif
        if(!helpPage)return;
        if(commandWaiting(helpCommand)){
            auto text=takeCommand(helpCommand);
            std::istringstream in(text);std::string verb,stamp;in>>verb;mod::help::Place p=helpPage->place;
            if(verb=="at")in>>p.pivot>>p.x>>p.y;
            in>>stamp;
            if(stamp!=mod::runStamp())note("HELP ignored command for another process\n");
            else if(verb=="at"){helpPage->close();helpPage->place=p;std::ostringstream o;o<<"HELP at "<<p.pivot<<" "<<p.x<<" "<<p.y<<"\n";note(o.str().c_str());}
            else if(verb=="show"||verb=="hide")helpHeld=verb=="show";
        }
        mod::help::Facts f;f.ping=config.groupPings&&crowd?mod::grouppings::PingKey:0;f.pingAim=config.groupPings&&crowd;f.like=config.groupPings&&crowd;f.gestures=config.gestures;f.rescue=(config.groupRescue||config.groupPullFree)&&crowd&&keyFree(mod::rescue::Key)?mod::rescue::Key:0;f.pullFree=config.groupPullFree;f.route=config.routeRecordKey;
        f.play=finder?config.playKey:0;f.build=editor?config.strandboxKey:0;
        f.handover=config.groupHandover&&crowd&&keyFree(config.handoverKey)?config.handoverKey:0;
        f.carry=config.groupCarry&&crowd&&keyFree(mod::carryplayer::Key)?mod::carryplayer::Key:0;
        f.load=config.groupLoad&&config.groupHandover&&crowd&&keyFree(config.handoverKey)?config.handoverKey:0;
        f.roster=config.groupRoster&&crowd&&keyFree(mod::roster::ListKey);
        f.routeTogether=config.routeTogether&&crowd;
        f.materials=config.testMode.on?config.testMode.materialsKey:0;f.debug=config.testMode.on&&debugMenu?mod::debugmenu::Key:0;f.server=infoScreen&&infoKeyFree()?mod::serverinfo::Key:0;f.chat=chatBox&&chatLink&&chatLink->counters().on&&keyFree(mod::chat::Key)?mod::chat::Key:0;
        f.quickChat=quickWheel&&chatLink&&chatLink->counters().on&&keyFree(mod::quickchat::Key)?mod::quickchat::Key:0;
        f.pullFree=config.groupPullFree&&crowd;f.group=groupKeyHere();f.status=config.statusScreen?config.statusKey:0;f.ride=config.othersVehicles?config.passengerKey:0;helpFacts=f;
        helpPage->tick(helpHeld||modKey(mod::help::Key),cache.available&&!cache.gated&&gameEvent&&!gameEvent(),f,now);
    }
    void Runtime::tickNotices(uint64_t now) {
        if(!noticeTest&&!config.strandNotices&&!routeTold&&!jobTold&&!config.testMode.on&&!config.chat&&!config.groupPings&&!config.groupOrders&&!config.groupReplays&&!config.groupSignals&&!config.groupHandover&&!config.lostCargoNotices&&!config.groupMaterials&&!config.groupRescue&&!config.travel&&!config.groupVoidouts&&!config.groupScan&&!config.groupTogether&&!config.groupCarry&&!config.groupBosses&&!config.groupPullFree&&!config.spectate&&storyLines.empty()&&(!notices||!notices->pending()))return;
#ifndef MOD_FAKE_NETWORK
        if(!noticeApi&&!noticeTried){
            auto* sp=&*sampler;if(!noticeJob.ready([sp]{return mod::notice::nativeApi(*sp);}))return;   // checked beside the game
            noticeTried=true;
            try{noticeApi=noticeJob.job.get();note("NOTICE on\n");}
            catch(const std::exception& e){note((std::string("NOTICE unavailable: ")+e.what()+"\n").c_str());}}
#else
        if(!noticeApi){mod::notice::Api a;a.show=[this](const std::u16string& text,uint8_t){fakeNotices.push_back(text);fakeNoticeColours.push_back(0);return true;};
            a.showColoured=[this](const mod::colours::Text& t,uint8_t){fakeNotices.push_back(t.text);fakeNoticeColours.push_back(t.rgb);return true;};noticeApi=a;}
#endif
        if(!noticeApi)return;
        if(noticeTest){noticeTest=false;note((hudCoverWanted.load()?hudTold(u"OpenStrand: test notice.",0):noticeApi->show(u"OpenStrand: test notice.",mod::notice::PlainIcon))?"NOTICE test shown\n":"NOTICE test refused: no info log now\n");}
#ifndef MOD_MUTANT_STRAND_GATE
        if(!config.strandNotices&&!routeTold&&!jobTold&&!config.testMode.on&&!config.chat&&!config.groupPings&&!config.groupOrders&&!config.groupReplays&&!config.groupSignals&&!config.groupHandover&&!config.lostCargoNotices&&!config.groupMaterials&&!config.groupRescue&&!config.travel&&!config.groupVoidouts&&!config.groupScan&&!config.groupTogether&&!config.groupCarry&&!config.groupBosses&&!config.groupPullFree&&!config.spectate&&storyLines.empty()&&(!notices||!notices->pending()))return;
#else
        if(!config.testMode.on)return;   // the mutant: strand lines only in test mode
#endif
        if(!notices){mod::notice::Api told=*noticeApi;   // where the player looks now: the game's info log, or the overlay while it covers the HUD
            told.show=[this,show=noticeApi->show](const std::u16string& t,uint8_t icon){return hudCoverWanted.load()?hudTold(t,0):show(feedWords(t),icon);};
            if(noticeApi->showColoured)told.showColoured=[this,show=noticeApi->showColoured](const mod::colours::Text& t,uint8_t icon){
                if(hudCoverWanted.load())return hudTold(t.text,t.rgb);
                auto w=t;w.text=feedWords(t.text);if(w.text!=t.text&&w.text.compare(0,w.nameUnits,t.text,0,t.nameUnits)!=0){w.nameUnits=0;w.rgb=0;}   // the name stands somewhere else now: no colour on other words
                return show(w,icon);};
            notices=std::make_unique<mod::notice::Notifier>(told,[this](const std::string& row){note(row.c_str());});}
        {for(auto& line:routeLines)notices->route(line,now);routeLines.clear();}   // the route challenge's lines (tickRoute)
        {for(auto& line:jobLines)notices->route(line,now);jobLines.clear();}   // the job's lines (tickJobs)
        {for(auto& line:replayLines)notices->route(line,now);replayLines.clear();}   // boss replays together (replayStep), finished lines
        {for(auto& line:storyLines)notices->story(line,now);storyLines.clear();}   // story cases, decisions, bosses and save offers
        for(auto& line:testLines)notices->test(line,now);   // test mode's lines (tickTestMode), finished like the strand's
        testLines.clear();
        for(auto& line:chatLines)notices->chat(line.text,now,config.playerColours?line.rgb:0,line.nameUnits);   // what the players said (tickChat)
        chatLines.clear();
        for(auto& line:pingLines)notices->ping(line.text,now,line.rgb,line.nameUnits);   // the others' pings (tickGroupPings)
        pingLines.clear();
        for(auto& line:scanLines)notices->ping(line,now);   // the others' Odradek scans (tickGroupScan)
        scanLines.clear();
        for(auto& l:groupSignalLines)notices->event(l.kind,l.name,now);   // the players near: down, caught, calling (tickGroupSignals)
        groupSignalLines.clear();
        for(auto& line:handoverLines)notices->strand(line,now);   // cargo handed over (tickGroupHandover)
        handoverLines.clear();
        for(auto& line:rescueLines)notices->ping(line,now);   // blood given and taken (tickGroupRescue)
        rescueLines.clear();
        for(auto& line:carryLines)notices->ping(line,now);   // carrying and being carried (tickGroupCarry)
        carryLines.clear();
        for(auto& line:orderLines)notices->strand(line,now);   // orders taken together (tickGroupOrders), finished like the strand's
        orderLines.clear();
        for(auto& line:supplyLines)notices->strand(line,now);   // the builder's credits (tickGroupMaterials)
        supplyLines.clear();
        for(auto& line:voidLines)notices->strand(line,now);
        voidLines.clear();
        for(auto& line:deliveryLines)notices->strand(line,now);   // deliveries made together (tickGroupTogether)
        deliveryLines.clear();
        for(auto& line:spectateLines)notices->strand(line,now);
        spectateLines.clear();
        if(strandPoller&&config.strandNotices){for(auto& row:strandPoller->logs())note(row.c_str());for(auto& line:strandPoller->lines())notices->strand(line,now);}
#ifdef MOD_MUTANT_OFFER_LINES
        else if(strandPoller){for(auto& line:strandPoller->lines())notices->strand(line,now);}
#endif
        if(lostReader){for(auto& row:lostReader->logs())note(row.c_str());for(auto& line:lostReader->lines())notices->strand(line,now);}   // lost cargo delivered (lostStart)
        const bool noticeWorld=poseAvailable&&!inEvent&&!worldGoing().second;
        notices->tick(now,noticeWorld);
    }
    std::string Runtime::keyName(unsigned vk){
        if((vk>='A'&&vk<='Z')||(vk>='0'&&vk<='9'))return std::string(1,char(vk));
        if(vk>=0x70&&vk<=0x87)return "F"+std::to_string(vk-0x6f);
        switch(vk){case 0x20:return "Space";case 0x10:return "Shift";case 0x11:return "Ctrl";case 0x12:return "Alt";case 0x09:return "Tab";case 0x0d:return "Enter";case 0x1b:return "Esc";default:break;}
        std::ostringstream o;o<<"key 0x"<<std::hex<<vk;return o.str();}
    std::string Runtime::keyCap(unsigned vk){return common::ownkeys::cap(vk,keyName(vk));}
    std::u16string Runtime::wide(const std::string& t){return unicode::units(t);}   // UTF-8: a name in a line may have any letters
    void Runtime::tickVehicleBodies(uint64_t now,bool gameContext){
        if(vehicleBodyRequests.empty()||!sampler)return;
        auto anchor=anchorNow();
        // Never let an old-world request acquire an actor after a load/porter change.
        if(vehicleBodyPorter!=anchor.entity){vehicleBodyRequests.clear();vehicleBodyPorter=anchor.entity;note("VEHICLEBODY cancelled: porter/world changed\n");return;}
#ifdef MOD_FAKE_NETWORK
        const bool uiSafe=true;
#else
        auto ui=mod::ui::read(*sampler,sampler->base,anchor.pose.available);
        const auto busy=mod::ui::LoadingMask|mod::ui::PausedMask|mod::ui::MenuMask|mod::ui::CutsceneMask;
        const bool uiSafe=ui.flagsKnown&&!((ui.flags|ui.next)&busy);
#endif
        bool healthy=false;if(porterVitals){auto v=porterVitals(anchor.entity);healthy=v.known&&!v.dead&&!v.caught;}
        const bool safe=healthy&&anchor.pose.available&&!cache.gated&&!inEvent&&!cache.local.vehicle&&uiSafe;
        mod::vehiclebody::Gate g{mod::debugmenu::enabled(config)||config.parkedVehicles,config.puppetProbe,bool(gameContext),inWorldNow(),safe};
        // Both native APIs use the same actor reader and promotion adapter. Observations do not submit new requests.
        const auto* api=debugVehicles?&*debugVehicles:parkedApi?&*parkedApi:nullptr;
        if(!api)return;
        for(auto& p:vehicleBodyRequests){g.enabled=p.job?true:p.debug?mod::debugmenu::enabled(config):config.parkedVehicles;
            p.probe.step(now,g,*api,[this](const std::string& s){note((s+"\n").c_str());});}
        vehicleBodyRequests.erase(std::remove_if(vehicleBodyRequests.begin(),vehicleBodyRequests.end(),[](const auto& p){return p.probe.done();}),vehicleBodyRequests.end());
    }
    std::pair<uint32_t,uint64_t> Runtime::debugCargoIdentity(const mod::cargo::Record& r){return {r.index,r.slot};}
    void Runtime::debugLog(const std::string& s){if(!s.empty())note(("DEBUGACTION "+s+"\n").c_str());}
    bool Runtime::debugReplayCode(int packed){
        if(packed<mod::commands::ReplayFirst+mod::commands::ReplayPacked||packed>mod::commands::ReplayLast+mod::commands::ReplayPacked)return false;
        const auto flow=gameFlow();
        if(!flow||!testWritable||!testWritable(flow+0x80,4)||!testWritable(flow+0x8c,1))return false;
        debugLog("replay trigger: checking porter flag signature; then flag call (0x1a,1,0), GF+0x80 code, GF+0x8c ready");
        const bool sent=writeReplayCode(packed-256,true,true);
        debugLog(sent?"replay trigger: flag call and blackboard writes returned":"refused: replay trigger failed its checks");return sent;
    }
    std::string Runtime::debugApply(const mod::commands::DebugAction& action,uint64_t now){
        using K=mod::commands::DebugKind;auto anchor=anchorNow();
        mod::testmode::Gate gate;gate.gameThread=true;gate.porterReadable=anchor.entity&&anchor.pose.available;gate.inEvent=inEvent;
        if(porterVitals)gate.vitals=porterVitals(anchor.entity);
        const char* why=mod::testmode::refusal(gate);if(*why)return std::string("refused: ")+why;
        const auto status=testBlock?testBlock(anchor.entity):0;
        if(action.kind==K::Heal||action.kind==K::Stamina){
            if(!testWritable||!testPoke)return "refused: gauge writer unavailable";
            const auto r=mod::testmode::keepFull(gate,*sampler,status,action.kind==K::Heal,action.kind==K::Stamina,testWritable,testPoke);
            if(*r.refused)return std::string("refused: ")+r.refused;
            float value=0,maximum=0;const bool blood=action.kind==K::Heal;
            if(!status||!sampler->read(status+(blood?mod::testmode::BloodValue:mod::testmode::StaminaValue),&value,4)||!sampler->read(status+(blood?mod::testmode::BloodMax:mod::testmode::StaminaMax),&maximum,4)||!std::isfinite(value)||!std::isfinite(maximum)||maximum<=0||value!=maximum)return "refused: gauge readback is not full";
            return "observed: gauge full "+std::to_string(value);
        }
        if(action.kind==K::Battery){
            if(!testWritable||!testPoke)return "refused: battery writer unavailable";
            mod::testmode::keepBattery(gate,*sampler,status,anchor.entity,testWritable,testPoke);
            uint64_t battery=0;float v=0,m=0;
            if(!status||!sampler->read(anchor.entity+mod::testmode::EntityBattery,&battery,8)||!battery||!sampler->read(battery+mod::testmode::BatteryValue,&v,4)||!sampler->read(battery+mod::testmode::BatteryMax,&m,4)||!std::isfinite(v)||!std::isfinite(m)||m<=0||m>mod::testmode::GaugeCeiling||v!=m)return "refused: battery readback is not full";
            return "observed: porter battery full (vehicle charge unchanged)";
        }
        if(action.kind==K::Health){
            if(!rescueReady()){
                if(rescueTried)return "refused: the game's blood setter is unavailable (log: RESCUE)";
                debugHealthWaiting=action;debugHealthSince=now;   // set once the check beside the game is done (live gn192)
                return "queued: blood "+std::to_string(action.value)+" is set once the game's blood setter is checked (at most 15 s)";}
            if(!rescueApi->set(status,float(action.value)))return "refused: blood must be positive and at most the porter's maximum";
            float v=0,m=0;if(!rescueApi->read(status,v,m)||std::fabs(v-float(action.value))>.01f)return "refused: blood readback differs (continuous keep-full or game floor?)";
            return "observed: blood "+std::to_string(v);
        }
        if(action.kind==K::Cargo||action.kind==K::Material){
            const uint32_t key=action.kind==K::Cargo?uint32_t(action.value):mod::testmode::Materials[size_t(action.value)].hash;
            if(!cargoCreate||!testRecords)return "refused: cargo creator requires puppet_probe";
            if(!mod::commands::debugCatalogueKey([this](uint64_t p,void* v,size_t n){return sampler->read(p,v,n);},sampler->base,key))return "refused: key not found in the loaded catalogue";
            auto records=testRecords(mod::cargo::MaxRecords);debugDropper.observe(records,now);
            auto t=mod::puppet::transform(anchor.pose);auto drop=debugDropper.press(now,t.position,t.rotation[3],t.rotation[4],{key});
            if(drop.drops.empty())return "refused: "+drop.refused;
            DebugCargo pending;pending.key=key;pending.at=drop.drops[0].at;pending.since=now;
            for(auto& r:records)pending.before.insert(debugCargoIdentity(r));
            t.position=pending.at;cargoCreate(key,t);debugCargoRequests.push_back(std::move(pending));
            return "queued: real cargo key "+std::to_string(key)+" behind porter; awaiting a new world record";
        }
        if(action.kind==K::Truck||action.kind==K::Bike){
            if(!config.puppetProbe)return "refused: experimental vehicle body promotion requires puppet_probe";
            if(!mod::commands::debugVehicleRoom(debugVehiclesAsked))return "refused: four debug vehicle requests per world; reload to reset";
            if(!debugVehicles){
#ifdef MOD_FAKE_NETWORK
                debugVehicles=fakeParkedApi();
#else
                debugVehicles=mod::parked::nativeApi(*sampler);
#endif
            }
            mod::parked::Vehicle v;v.id="ydebug-"+std::to_string(std::hash<std::string>{}(mod::runStamp()))+"-"+std::to_string(++debugVehicleSerial);
            v.kind=action.kind==K::Truck?2:1;v.at.position=action.at;v.area=gameArea;
            {auto t=mod::puppet::transform(anchor.pose);bool sane=true;for(float r:t.rotation)sane=sane&&std::isfinite(r)&&std::fabs(r)<=1.01f;
                if(sane)v.at.rotation=t.rotation;}   // facing the way the porter faces, so it lies along his line of sight
            DebugVehicle request{v.id,now,false,v.kind,action.at,{}};
            if(debugVehicles->unitActors)for(auto& a:debugVehicles->unitActors(v.kind))request.before.insert(a.actor);   // what the unit had
            if(!debugVehicles->spawn(v))return "refused: vehicle unit/resource unavailable";
            if(vehicleBodyPorter!=anchor.entity)vehicleBodyRequests.clear();
            vehicleBodyPorter=anchor.entity;vehicleBodyRequests.push_back({mod::vehiclebody::Probe(v,request.before,now),true});
            debugVehicleRequests.push_back(std::move(request));++debugVehiclesAsked;
            return "queued: UNVERIFIED actor-backed vehicle "+v.id+"; may be saved; prompt/driving not established";
        }
        return "refused: unknown action";
    }
    void Runtime::tickDebugActions(uint64_t now){
        if(!sampler||modFolder.empty())return;
        const auto file=modFolder/"puppet.debug";
        const bool wanted=commandWaiting(file);
        const bool on=mod::debugmenu::enabled(config);
        if(on)rescueReady();   // the blood setter's check starts beside the game as soon as the actions are on
        if(on&&!wanted&&!debugActions.waiting()){   // follow the room while idle, cheaply
            const int room=inPrivateRoom();
            if(room!=1)debugRoomSettled=false;
            else if(!debugRoomSettled){auto ui=mod::ui::read(*sampler,sampler->base,true);
                if(ui.flagsKnown&&(ui.flags&mod::ui::bit(3))&&(ui.flags&mod::ui::bit(39)))debugRoomSettled=true;}
        }
        if(!wanted&&!debugActions.waiting()&&debugCargoRequests.empty()&&debugVehicleRequests.empty()&&!debugHealthWaiting)return;
        auto anchor=anchorNow();
        if(debugPorter!=anchor.entity){
            debugDropper=mod::testmode::Dropper{};debugCargoRequests.clear();debugVehicleRequests.clear();debugVehiclesAsked=0;debugPorter=anchor.entity;
            if(debugHealthWaiting){debugHealthWaiting.reset();debugLog("refused: blood not set: the porter changed while the setter was checked");}
        }
        mod::commands::DebugState state;state.enabled=on;state.thread=true;state.identity=anchor.entity;
        if(porterVitals){auto vitals=porterVitals(anchor.entity);state.healthy=anchor.pose.available&&vitals.known&&!vitals.dead&&!vitals.caught;}
        state.world=inWorldNow();
        auto ui=mod::ui::read(*sampler,sampler->base,anchor.pose.available);
        const uint64_t flags=ui.flags|ui.next;
        state.room=inPrivateRoom()==1&&ui.flagsKnown&&(ui.flags&mod::ui::bit(3));
        if(!state.room)debugRoomSettled=false;else if(ui.flags&mod::ui::bit(39))debugRoomSettled=true;
        state.settled=state.room&&debugRoomSettled;
        state.figures=state.settled&&(ui.flags&mod::ui::bit(6));   // live: the figures view reads PrivateRoom + Cutscene
        // In the room the figures view is a cutscene, so the room's own gate leaves cutscenes out.
        const auto stop=mod::ui::LoadingMask|mod::ui::PausedMask|mod::ui::MenuMask|mod::ui::bit(13)|mod::ui::bit(15)|mod::ui::bit(42)|mod::ui::bit(43);
        const auto forbidden=stop|mod::ui::CutsceneMask;
        state.busy=!ui.flagsKnown||(flags&(state.room?stop:forbidden))||(!state.room&&!state.world);
#ifdef MOD_FAKE_NETWORK
        state.busy=inEvent;
#endif
        mod::commands::DebugApi api;
        api.apply=[this,now](const mod::commands::DebugAction& a){return debugApply(a,now);};
        api.replayCode=[this](int code){return debugReplayCode(code);};
        try{
            debugLog(debugActions.poll(state,api,now));
            if(wanted){const auto text=takeCommand(file,"debug");auto action=mod::commands::parseDebug(text,mod::runStamp());
                debugLog(action?debugActions.run(*action,state,api,now):"refused: malformed debug command or wrong stamp");}
            if(debugHealthWaiting&&(!state.enabled||(rescueTried&&!rescueApi)||now>=debugHealthSince+15000)){debugHealthWaiting.reset();
                debugLog(state.enabled&&!rescueApi&&rescueTried?"refused: the game's blood setter is unavailable (log: RESCUE)":"refused: blood not set within 15 s (setter check, a game event or the gate)");}
            if(!state.enabled||!state.healthy||state.busy||now<debugObserveAt)return;
            if(debugHealthWaiting&&rescueApi&&state.world&&!state.room){auto a=*debugHealthWaiting;debugHealthWaiting.reset();debugLog(debugApply(a,now));}
            debugObserveAt=now+500;
            if(!debugCargoRequests.empty()&&testRecords){auto records=testRecords(mod::cargo::MaxRecords);debugDropper.observe(records,now);
                for(auto it=debugCargoRequests.begin();it!=debugCargoRequests.end();){bool found=false;
                    for(auto& r:records){double d=0;for(size_t k=0;k<3;++k)d+=(r.position[k]-it->at[k])*(r.position[k]-it->at[k]);
                        if(r.hash==it->key&&mod::cargo::location(r)==mod::cargo::InWorld&&!it->before.count(debugCargoIdentity(r))&&d<=4){found=true;debugLog("observed: cargo key "+std::to_string(r.hash)+" record "+std::to_string(r.index));break;}}
                    if(found||now>=it->since+10000){if(!found)debugLog("refused: cargo request timed out without a new matching record");it=debugCargoRequests.erase(it);}else ++it;}}
            // The new vehicle is the unit's new actor at the asked spot (parked::arrival); whether the id route (`copies`)
            // names it too is logged, as are the actor's source bits and id (live gn192: `copies` did not).
            if(debugVehicles){auto copies=debugVehicles->copies();for(auto& request:debugVehicleRequests)if(!request.done){
                auto named=copies.find(request.id);const bool byId=named!=copies.end()&&named->second.actor&&named->second.entity;
                std::optional<mod::parked::UnitActor> found;if(debugVehicles->unitActors)found=mod::parked::arrival(debugVehicles->unitActors(request.kind),request.before,request.at);
                if(found){request.done=true;double d=0;for(size_t k=0;k<3;++k)d+=(found->at[k]-request.at[k])*(found->at[k]-request.at[k]);
                    std::ostringstream o;o.setf(std::ios::fixed);o.precision(2);
                    o<<"observed: actor and entity for "<<request.id<<" "<<std::sqrt(d)<<" m from the asked spot (actor 0x"<<std::hex<<found->actor<<", source bits 0x"<<found->flags<<std::dec
                     <<", id '"<<found->id<<"', "<<(byId?"named by id":"not named by id")<<"); check Use Vehicle and driving live";debugLog(o.str());}
                else if(byId){request.done=true;debugLog("observed: actor and entity for "+request.id+" (by id only; not found new at the asked spot); check Use Vehicle and driving live");}
                else if(now>=request.since+DebugVehicleMs){request.done=true;
                    std::ostringstream o;o<<"refused: vehicle request timed out without actor and entity: "<<request.id;
                    if(debugVehicles->unitActors){if(auto bare=mod::parked::arrival(debugVehicles->unitActors(request.kind),request.before,request.at,false)){
                        double d=0;for(size_t k=0;k<3;++k)d+=(bare->at[k]-request.at[k])*(bare->at[k]-request.at[k]);o.setf(std::ios::fixed);o.precision(2);
                        o<<"; a new actor stands "<<std::sqrt(d)<<" m from the asked spot without an entity (actor 0x"<<std::hex<<bare->actor<<", source bits 0x"<<bare->flags<<std::dec
                         <<", LOD "<<bare->lod<<", id '"<<bare->id<<"', "<<(named!=copies.end()?"named by id":"not named by id")<<"): nothing drawn";}
                        else o<<"; no new actor of that unit near the asked spot";}
                    debugLog(o.str());}}}
            // Concluded requests go: an empty list lets this tick return early again.
            debugVehicleRequests.erase(std::remove_if(debugVehicleRequests.begin(),debugVehicleRequests.end(),[](const DebugVehicle& r){return r.done;}),debugVehicleRequests.end());
        }catch(const std::exception& e){debugLog(std::string("refused: ")+e.what());}
    }
    void Runtime::tickTestMode(uint64_t now){
        const auto& t=config.testMode;if(!t.on||!sampler)return;
        auto anchor=anchorNow();const bool readable=anchor.entity&&anchor.pose.available;
        if(!testNoted){testNoted=true;testStamina=t.stamina;testBlood=t.blood;testBattery=t.battery;
            auto missing=mod::testmode::missingNames();
            note(("TESTMODE on: materials "+(t.materialsKey?"on "+keyName(t.materialsKey)+(missing.empty()?std::string():" (no crate known yet for "+missing+")"):std::string("off"))
                  +", stamina "+(t.stamina?"on":"off")+", blood "+(t.blood?"on":"off")
                  +(t.battery?", battery on (the porter's; a vehicle's charge field is not known for this build)":", battery off")+"\n").c_str());}
        if(!testAnnounced&&readable&&!inEvent){testAnnounced=true;
            std::string what=t.stamina&&t.blood?"unlimited stamina and blood":t.stamina?"unlimited stamina":t.blood?"unlimited blood":"";
            std::string keys=t.materialsKey&&testCreate?keyName(t.materialsKey)+" drops material crates":"";
            testLines.push_back(wide("Test mode is on"+(what.empty()&&keys.empty()?std::string("."):": "+what+(what.empty()||keys.empty()?"":"; ")+keys+".")));}
        mod::testmode::Gate gate;gate.gameThread=true;gate.porterReadable=readable;gate.inEvent=inEvent;
        if(readable&&porterVitals)gate.vitals=porterVitals(anchor.entity);
        // Materials: what of his crates still lies on the ground, twice a second while he has some out (quick scans up to
        // the mark of a full one, a full scan every 4 s, as the shared cargo reads the table); then the key.
        if(t.materialsKey&&testCreate){
            if(testRecords&&testDropper.onGround()&&now>=testReadAt){testReadAt=now+500;const bool full=now>=testFullAt;if(full)testFullAt=now+mod::activeTimers().cargoFullScanMs;
                auto records=testRecords(full?mod::cargo::MaxRecords:testLimit);if(full)testLimit=mod::cargo::scanLimit(records);
                testDropper.observe(records,now);}
            if(testEdge.pressed(modKey(t.materialsKey),now)){
                const char* why=mod::testmode::refusal(gate);mod::testmode::Dropper::Result r;
                if(*why)r.refused=why;
                else{auto tr=mod::puppet::transform(anchor.pose);r=testDropper.press(now,tr.position,tr.rotation[3],tr.rotation[4],mod::testmode::knownHashes());}
                if(r.drops.empty()){++testRefused;note(("TESTMODE materials refused: "+r.refused+"\n").c_str());
                    if(r.refused.find("on the ground")!=std::string::npos)testLines.push_back(wide("Test mode: "+std::to_string(mod::testmode::Dropper::MaxOnGround)+" of your crates are on the ground already."));}
                else{
                    for(auto& d:r.drops){mod::puppet::Transform at;at.position=d.at;at.rotation={1,0,0,0,1,0,0,0,1};testCreate(d.hash,at);}
                    ++testSets;testCrates+=unsigned(r.drops.size());
                    note(("TESTMODE materials dropped: "+std::to_string(r.drops.size())+" crates, "+std::to_string(testDropper.onGround())+" of yours on the ground\n").c_str());
                    testLines.push_back(u"Test mode: materials dropped.");}
            }
        }
        // Blood and stamina, ten times a second.
#ifndef MUTANT_TESTMODE_MENU_IGNORED
        const bool keepBlood=testBlood,keepStamina=testStamina,keepBattery=testBattery;
#else
        const bool keepBlood=t.blood,keepStamina=t.stamina,keepBattery=t.battery;
#endif
        if((keepBlood||keepStamina||keepBattery)&&now>=testGaugeAt){testGaugeAt=now+100;
            const uint64_t block=readable&&testBlock?testBlock(anchor.entity):0;
            auto k=mod::testmode::keepFull(gate,*sampler,block,keepBlood,keepStamina,testWritable,testPoke);
            testBloodWrites+=k.blood;testStaminaWrites+=k.stamina;
            if(keepBattery)testBatteryWrites+=mod::testmode::keepBattery(gate,*sampler,block,anchor.entity,testWritable,testPoke);
            if(testGaugeWhy!=k.refused){testGaugeWhy=k.refused;note(*k.refused?("TESTMODE gauges not kept: "+testGaugeWhy+"\n").c_str():"TESTMODE gauges kept full\n");}
        }
    }
    bool Runtime::dialogReady(){
        if(dialogState==0){
#ifndef MOD_FAKE_NETWORK
            auto* sp=&*sampler;if(!dialogJob.ready([sp]{return mod::dialog::nativeApi(*sp);}))return false;   // checked beside the game
            mod::dialog::Api game;bool has=true;try{game=dialogJob.job.get();}catch(const std::exception& e){has=false;note((std::string("DIALOGUE unavailable: ")+e.what()+"\n").c_str());}
            if(has||config.overlay){dialogApi=tongued(askPages(std::move(game)));dialogState=1;}else dialogState=2;
#else
            mod::dialog::Api api;
            api.free=[this]{return !fakeDialogUp;};api.showing=[this]{return fakeDialogUp;};
            api.open=[this](const mod::dialog::Request& r){fakeDialogUp=true;fakeDialogAnswer=mod::dialog::NoAnswer;fakeDialogBody=r.body;return true;};
            api.take=[this]{auto v=fakeDialogAnswer;fakeDialogAnswer=mod::dialog::NoAnswer;if(v!=mod::dialog::NoAnswer)fakeDialogUp=false;return v;};
            dialogApi=api;dialogState=1;
#endif
        }
        return dialogState==1;
    }
    bool Runtime::inWorldNow(){return cache.available&&!cache.gated&&gameEvent&&!gameEvent();}
    void Runtime::tickDebugMenu(uint64_t now){
        if(!config.testMode.on||!testNoted||!sampler||!dialogReady())return;
        if(!debugMenu){
            debugMenu=std::make_unique<mod::debugmenu::Menu>(*dialogApi,std::vector<mod::debugmenu::Item>{{u"Unlimited stamina",&testStamina},{u"Unlimited blood",&testBlood},{u"Unlimited battery (not vehicles yet)",&testBattery}},
                [this](const std::string& row){note(row.c_str());});
            note("DEBUGMENU on: F3\n");
        }
        debugMenu->tick(debugEdge.pressed(modKey(mod::debugmenu::Key),now),inWorldNow(),now);
    }
    void Runtime::menuEcho(const char* s){
        if(!menuListening.load(std::memory_order_relaxed)||!s)return;
        std::lock_guard<std::mutex> l(menuEchoLock);if(menuEchoLines.size()<16)menuEchoLines.emplace_back(s);
    }
    std::string Runtime::commandReady(const std::string& f){
        auto has=[](const std::filesystem::path& p){return !p.empty();};
        const std::string lab="needs puppet_probe (the lab's command files)";
        if(f=="puppet.debug")return mod::debugmenu::enabled(config)?"":"needs debug_menu or test mode";
        if(f=="puppet.job")return jobGlue&&has(jobCommand)?"":"needs jobs";
        if(f=="puppet.cargo")return has(cargoCommand)&&cargoCreate?"":lab;
        if(f=="puppet.ride")return has(rideCommand)?"":lab;
        if(f=="puppet.character")return has(characterCommand)&&otherBodies?"":lab;
        if(f=="puppet.double")return has(twinCommand)&&twin?"":lab;
        if(f=="puppet.gear")return has(gearCommand)&&gears?"":"needs puppet_probe and the gear copies";
        if(f=="puppet.marker")return has(markerCommand)?"":lab;
        if(f=="puppet.story")return config.puppetProbe&&has(storyCommand)?"":lab;
        if(f=="puppet.storyview")return config.puppetProbe&&has(storyViewCommand)?"":lab;
        if(f=="puppet.ui")return has(uiCommand)?"":lab;
        if(f=="puppet.handin")return has(handinCommand)&&config.gameThread&&dispatchVerified?"":lab;
        if(f=="puppet.vehicle")return vehicleMonitor&&has(vehicleCommand)?"":"no vehicle reader here";
        if(f=="puppet.environment")return environmentReader&&has(environmentCommand)?"":"no environment reader here";
        if(f=="puppet.help")return helpPage&&has(helpCommand)?"":"needs help_page";
        if(f=="puppet.chat")return chatBox&&has(chatCommand)?"":"needs chat";
        if(f=="puppet.spectate")return spectator&&has(spectateCommand)?"":"needs spectate";
        if(f=="puppet.groupmenu")return groupMenu?"":"needs group_menu, a group's server and a loaded world";
        if(f=="puppet.map")return mapLink&&has(mapCommand)?"":"needs player_map";
        if(f=="puppet.zipline")return config.groupZiplines&&!modFolder.empty()?"":"needs group_ziplines";
        return "not a command file of this mod";
    }
    std::string Runtime::panelStatus(){
        std::ostringstream o;o.setf(std::ios::fixed);o.precision(0);
        if(cache.available)o<<"At "<<cache.local.position[0]<<" "<<cache.local.position[2]<<" "<<cache.local.position[1];else o<<"Not in the world";
        o<<(inEvent?" | game event":"")<<" | players near "<<othersShown.size()<<" | commands "<<commandInbox.taken()<<"/"<<commandInbox.posted();
        if(config.testMode.on)o<<" | test mode";
        return o.str();
    }
    void Runtime::tickDebugPanel(uint64_t now){
        if(!mod::debugmenu::enabled(config)||!sampler)return;
        if(!panelHud){
#ifndef MOD_FAKE_NETWORK
            if(panelHudTried)return;
            auto* sp=&*sampler;if(!panelHudJob.ready([sp]{return mod::help::nativeApi(*sp);}))return;   // checked beside the game
            panelHudTried=true;
            try{panelHud=tongued(panelHudJob.job.get());}catch(const std::exception& e){note((std::string("DEBUGMENU panel unavailable: ")+e.what()+"\n").c_str());return;}
#else
            mod::help::Api a;a.show=[this](const std::u16string&,const std::u16string& text,const mod::help::Place&){fakeTelop=text;return true;};a.hide=[this]{fakeTelop.clear();};panelHud=a;
#endif
        }
        if(!debugPanel){
            mod::debugmenu::Facts f;
            if(config.testMode.on){f.stamina=&testStamina;f.blood=&testBlood;f.battery=&testBattery;f.materialsKey=config.testMode.materialsKey;}
            f.handoverKey=config.groupHandover?config.handoverKey:0x48;f.passengerKey=config.othersVehicles?config.passengerKey:0;
            f.routeKey=config.routeRecordKey;f.materials=mod::testmode::knownHashes();
            f.strandbox=editor!=nullptr;f.jobBoard=jobBoard!=nullptr;
            mod::debugmenu::Hooks h;h.stamp=mod::runStamp();
            h.ready=[this](const std::string& file){return commandReady(file);};
            h.post=[this](const std::string& file,const std::string& text){return commandInbox.post(file,text,mod::nowMs());};
            h.press=[](unsigned vk,uint64_t holdMs){const uint64_t from=mod::nowMs()+150;   // after the menu has given the keys back
                menuKeyUntil.store(0);menuKey.store(vk,std::memory_order_release);menuKeyFrom.store(from);menuKeyUntil.store(from+holdMs);};
            h.status=[this]{return panelStatus();};
            h.context=[this]{mod::debugmenu::Context c;if(cache.available){c.hereKnown=true;c.here={cache.local.position[0],cache.local.position[2],cache.local.position[1]};}
                auto anchor=anchorNow();   // his facing: rotation row 1 in the ground plane, as test mode's crates use it
                if(anchor.entity&&anchor.pose.available){auto t=mod::puppet::transform(anchor.pose);const double fx=t.rotation[3],fy=t.rotation[4],l=std::hypot(fx,fy);
                    if(std::isfinite(l)&&l>0.5){c.facingKnown=true;c.forward={fx/l,fy/l};}}
                return c;};
            mod::debugmenu::Hud hud;auto api=*panelHud;mod::help::Place place;place.x=140;place.y=120;
            hud.show=[api,place](const std::u16string& title,const std::u16string& body){return api.show(title,body,place);};hud.hide=api.hide;
            debugPanel=std::make_unique<mod::debugmenu::Panel>(mod::debugmenu::catalogue(f),std::move(h),std::move(hud),[this](const std::string& row){note(row.c_str());});
#ifndef MOD_FAKE_NETWORK
            panelKeys=mod::chat::nativeKeyboard();
#else
            panelKeys.take=[]{return true;};panelKeys.give=[]{};panelKeys.presses=[]{return std::vector<mod::chat::Press>{};};
#endif
            menuListening=true;
            note("DEBUGMENU panel on: F7 (pad: both sticks)\n");
        }
        for(auto& d:commandInbox.expire(now)){
            auto line="not taken in "+std::to_string(mod::commands::TakeWithinMs/1000)+" s: "+d.file+" "+d.text.substr(0,d.text.find(' '));
            debugPanel->note(line);note(("DEBUGMENU "+line+"\n").c_str());}
        std::vector<mod::debugmenu::Nav> keys;bool toggle=false;
        const auto menuFile=modFolder.empty()?std::filesystem::path():modFolder/"puppet.menu";
        if(commandWaiting(menuFile)){
            auto cmd=mod::debugmenu::parseScripted(takeCommand(menuFile),mod::runStamp());
            using K=mod::debugmenu::Scripted::Kind;
            if(cmd.kind==K::Open)toggle=!debugPanel->isOpen();
            else if(cmd.kind==K::Close){if(debugPanel->isOpen())toggle=true;}
            else if(cmd.kind==K::Key&&jobBoard&&jobBoard->shown())jobBoardKey(cmd.key);   // the job board has the telop
            else if(cmd.kind==K::Key&&editor&&editor->shown()){   // Strandbox has the telop: the key is its
                using N=mod::debugmenu::Nav;using E=mod::jobeditor::Key;const N k=cmd.key;
                strandboxKey(k==N::Up?E::Up:k==N::Down?E::Down:k==N::Left?E::Left:k==N::Right?E::Right:k==N::Enter?E::Enter:k==N::Back?E::Back:k==N::PageUp?E::PageUp:E::PageDown,now);}
            else if(cmd.kind==K::Key)keys.push_back(cmd.key);
            else if(cmd.kind==K::Run)debugPanel->run(cmd.id,cmd.values,now);
            else note("DEBUGMENU ignored command for another process or malformed command\n");
        }
        const bool typing=chatBox&&chatBox->typing();
        if(panelEdge.pressed(!typing&&!spectating()&&ownKey(mod::debugmenu::PanelKey),now))toggle=true;
        uint16_t pad=mod::debugmenu::nativePad();
        if(padShared.enabled.load(std::memory_order_acquire)){   // a pad script's buttons too (the proxy gives them to the game; live gn164)
            std::lock_guard<std::mutex> l(padShared.lock);mod::pad::Gamepad g;if(padShared.player.sample(mod::nowMs(),g))pad|=g.buttons;}
        if(mod::debugmenu::padChord(panelPad,pad))toggle=true;
        else if(debugPanel->isOpen())for(auto k:mod::debugmenu::padKeys(panelPad,pad))keys.push_back(k);
        panelPad=pad;
        const bool allowed=inWorldNow()&&!typing&&!spectating()&&!(quickWheel&&quickWheel->open())&&!(debugMenu&&debugMenu->open())&&!(infoScreen&&infoScreen->open())&&(!dialogApi||dialogApi->free());
        if(toggle&&!debugPanel->isOpen()&&strandboxToggle())toggle=false;   // a Strandbox draft open: F7 shows or hides it
        if(toggle){
            if(debugPanel->isOpen())debugPanel->close();
            else if(allowed)debugPanel->open(now);
            else note("DEBUGMENU panel not now: not in the world, a game event, or another menu is up\n");}
        if(debugPanel->isOpen()&&!panelKeysTaken){panelKeysTaken=panelKeys.take();}
        if(panelKeysTaken)for(auto& p:panelKeys.presses()){
            using P=mod::chat::Press;
            switch(p.kind){case P::Up:keys.push_back(mod::debugmenu::Nav::Up);break;case P::Down:keys.push_back(mod::debugmenu::Nav::Down);break;
                case P::Left:keys.push_back(mod::debugmenu::Nav::Left);break;case P::Right:keys.push_back(mod::debugmenu::Nav::Right);break;
                case P::PageUp:keys.push_back(mod::debugmenu::Nav::PageUp);break;case P::PageDown:keys.push_back(mod::debugmenu::Nav::PageDown);break;
                case P::Enter:keys.push_back(mod::debugmenu::Nav::Enter);break;case P::Escape:case P::Back:keys.push_back(mod::debugmenu::Nav::Back);break;default:break;}}
        for(auto k:keys)debugPanel->key(k,now);
        {std::deque<std::string> lines;{std::lock_guard<std::mutex> l(menuEchoLock);lines.swap(menuEchoLines);}
         for(auto& line:lines)debugPanel->heard(line,now);}
        debugPanel->tick(allowed,now);
        if(!debugPanel->isOpen()&&panelKeysTaken){panelKeysTaken=false;if(!typing)panelKeys.give();}
        menuOpenNow.store(debugPanel->isOpen(),std::memory_order_relaxed);
    }
    std::optional<Runtime::ServerAt> Runtime::serverAt() const {
        const std::string& url=config.onlineServer;if(url.empty())return std::nullopt;
        const size_t colon=url.find(':',7),slash=url.find('/',7);if(colon==std::string::npos||slash==std::string::npos)return std::nullopt;
        auto address=mod::peerAddress(url.substr(7,colon-7));if(!address)return std::nullopt;
        ServerAt at;at.address=*address;at.port=uint16_t(std::stoul(url.substr(colon+1,slash-colon-1)));at.base=mod::serverApiBase(url).value_or(std::string());return at;
    }
    bool Runtime::keyFree(unsigned k) const {return config.passengerKey!=k&&config.routeRecordKey!=k&&config.testMode.materialsKey!=k;}
    mod::travel::State Runtime::travelState(uint64_t now){
        mod::travel::State s;s.play=inWorldNow()&&!(cache.local.flags&(ds::PrivateRoom|ds::Down|ds::Caught|ds::Passenger))&&provider&&!provider->isInCutsceneOrLoading()&&!rider.riding()&&!(anchorNow().entity&&doubleBusy(anchorNow().entity))&&!(chatBox&&chatBox->typing());
        s.open=inWorldNow()&&!(cache.local.flags&(ds::PrivateRoom|ds::Caught))&&provider&&!provider->isInCutsceneOrLoading();
        mod::vehicle::Reader reader(*sampler);auto v=reader.read(mod::nowUs());
        if(v.available&&v.coherent)s.vehicle=v.riding;
        s.cases=routeCases(now,true);return s;
    }

#ifndef _WIN32
#pragma GCC visibility pop
#endif
} // namespace mod_runtime
