#include "playflow.h"
#include "advice.h"
#include "../common/utf8.h"
#include <algorithm>
#include <cctype>
#include <cstdio>

namespace launcher::playflow {
namespace pt=playthroughs;
namespace {
std::string two(int v){return std::string(v<10?"0":"")+std::to_string(v);}
// Days since 1970-01-01 to a civil date (Howard Hinnant's algorithm), so the text needs neither a locale nor a time zone database.
void civil(int64_t z,int& y,int& m,int& d){
    z+=719468;int64_t era=(z>=0?z:z-146096)/146097;auto doe=unsigned(z-era*146097);
    auto yoe=(doe-doe/1460+doe/36524-doe/146096)/365;int64_t yy=int64_t(yoe)+era*400;
    auto doy=doe-(365*yoe+yoe/4-yoe/100);auto mp=(5*doy+2)/153;
    d=int(doy-(153*mp+2)/5+1);m=int(mp<10?mp+3:mp-9);y=int(yy+(m<=2));
}
// The play time of the newest save, as its title says it. `playSeconds` is the most of all the saves there (who is further ahead)
// and would not match the title and place shown beside it.
int64_t shownSeconds(const pt::Summary& s){auto t=pt::playSecondsOfTitle(s.title);return t>=0?t:s.playSeconds;}
std::string placeAndTime(const pt::Summary& s){
    std::string out=s.place;auto t=playTime(shownSeconds(s));
    if(!t.empty())out+=(out.empty()?"":", ")+t;
    return out;
}
}

// ---- host settings ----
HostSettings hostSettings(const std::string& ini) {
    HostSettings h;
    if(auto st=storyFrom(strand::iniGet(ini,"launcher","host_story")))h.story=*st;
#ifndef MUTANT_PLAYFLOW_SHARED
    else if(strand::iniGet(ini,"launcher","host_story").empty()&&advice::fresh(ini))h.story=Story::Shared;   // a launcher that was never started; one that was used keeps what it did
#endif
    h.world=strand::iniGet(ini,"launcher","host_world")=="1";h.worldWasSet=strand::iniGet(ini,"launcher","world_was_set")=="1";
    return h;
}
std::vector<std::string> worldRules(const HostSettings& h,const std::string& openPlay,const std::string& jobs){
    if(openPlay.empty()||(!h.world&&!h.worldWasSet))return {};   // a server that does not know the rule; one the owner set in another way stays
    std::vector<std::string> sets;if(openPlay!=(h.world?"on":"off"))sets.push_back(h.world?"open_play=on":"open_play=off");
    if(h.world&&jobs=="nobody")sets.push_back("jobs=everyone");
    return sets;}
std::vector<std::pair<std::string,std::string>> hostPairs(const HostSettings& h) {
    return {{"host_story",text(h.story)},{"host_world",h.world?"1":"0"},{"world_was_set",h.worldWasSet?"1":"0"}};
}
const char* text(Story s) {return s==Story::Shared?"shared":"own";}
std::optional<Story> storyFrom(const std::string& v) {
    if(v=="shared")return Story::Shared;
    if(v=="own")return Story::Own;
    return std::nullopt;
}
const char* hostLabel(Story s) {
    return s==Story::Shared?"Shared story":"Each our own story";
}
std::string hostDescription(Story s) {
    if(s==Story::Shared)
        return "Recommended for playing the story with friends. Everyone plays the same story. This PC runs the server and keeps your newest save on it: a friend who joins starts from your save the first time, then continues their own.";
    return "Everyone plays their own story with their own saves. This PC runs the server, and players who are near each other see each other.";
}
std::string primaryLabel(Story s) {
    return s==Story::Shared?"Start the shared story":"Start the game";
}

// ---- words ----
std::string playTime(int64_t s) {
    if(s<0)return {};
    char b[48];std::snprintf(b,sizeof b,"%lld:%02lld:%02lld",(long long)(s/3600),(long long)(s/60%60),(long long)(s%60));return b;
}
std::string dateText(int64_t unix,int64_t offset) {
    if(unix<=0)return {};
    int64_t t=unix+offset,days=t/86400,rest=t%86400;if(rest<0){rest+=86400;--days;}
    int y,m,d;civil(days,y,m,d);
    return std::to_string(y)+"-"+two(m)+"-"+two(d)+" "+two(int(rest/3600))+":"+two(int(rest/60%60));
}
std::string playingLine(const pt::Playthrough& p,const pt::Summary& s) {
#ifndef MUTANT_PLAYFLOW_PLAYING
    if(!s.known)return "Playing: "+p.name+" - no save yet";
    auto where=placeAndTime(s);
    return "Playing: "+p.name+" - "+(where.empty()?s.title.empty()?std::string("a save"):s.title:where);
#else
    (void)s;return "Playing: "+p.name;
#endif
}
std::string kindText(pt::Kind k) {return k==pt::Kind::Shared?"shared story":"own story";}
std::string startText(pt::Start s) {
    switch(s) {
    case pt::Start::HostFirst:return "The host's save the first time, then my own";
    case pt::Start::HostAlways:return "The host's save every time";
    case pt::Start::Mine:return "My own save always";
    default:return "Ask me each time";
    }
}
const std::vector<pt::Start>& startChoices() {
    static const std::vector<pt::Start> v{pt::Start::HostFirst,pt::Start::HostAlways,pt::Start::Mine,pt::Start::Ask};
    return v;
}
std::string listRow(const pt::Playthrough& p,const pt::Summary& s,bool active,int64_t offset) {
    std::string row=p.name+(active?" (playing now)":"")+" | "+kindText(p.kind)+" | ";
    row+=s.known?(placeAndTime(s).empty()?std::string("a save"):placeAndTime(s)):std::string("no save yet");
    row+=" | "+(p.lastPlayed>0?"last played "+dateText(p.lastPlayed,offset):std::string("not played yet"));
    return row;
}
std::string saveLines(const pt::Summary& s,int64_t offset) {
    if(!s.known)return "No save yet.";
    std::string out;
    if(!s.title.empty())out+=s.title+"\n";
    if(!s.place.empty())out+=s.place+"\n";
    std::string when;
    if(shownSeconds(s)>=0)when="Play time "+playTime(shownSeconds(s));
    if(s.savedAt>0)when+=(when.empty()?"Saved ":", saved ")+dateText(s.savedAt,offset);
    if(!when.empty())out+=when+"\n";
    if(!out.empty())out.pop_back();
    return out.empty()?"A save.":out;
}
std::string detailText(const pt::Playthrough& p,const pt::Summary& s,bool active,size_t history,int64_t offset) {
    std::string out=p.name+"\n"+kindText(p.kind)+(p.kind==pt::Kind::Shared?" for one group server":"")+(active?". You are playing it now.":".")+"\n\n";
    out+="Newest save\n"+saveLines(s,offset)+"\n\n";
    if(p.kind==pt::Kind::Shared){
        out+=p.hostFingerprint.empty()?"It has not taken the host's save yet.\n":"It took the host's save.\n";
        out+="A server can decide this for all its players: then the host decides.\n";
    }
    out+="History: "+std::to_string(history)+(history==1?" earlier save set is":" earlier save sets are")+" kept.";
    return out;
}
ServiceSave serviceSave(const pt::Store& s) {
    if(s.field(s.active(),ServiceField)=="1")return {};
#ifndef MUTANT_PLAYFLOW_SERVICE_AGAIN
    for(auto& p:s.list())if(s.field(p.id,ServiceField)=="1")return {ServiceSave::Switch,p.id};
#endif
    return {ServiceSave::Make,""};
}
ServiceLeave serviceLeave(const pt::Store& s) {
    ServiceLeave out;
#ifndef MUTANT_PLAYFLOW_SERVICE_STAYS
    if(s.field(s.active(),ServiceField)!="1")return out;
#else
    return out;
#endif
    out.leaves=true;
    const auto before=s.field(s.active(),ServiceBefore);
    if(s.get(before)&&s.field(before,ServiceField)!="1"){out.id=before;return out;}
    int64_t newest=-1;
    for(auto& p:s.list())if(p.id!=s.active()&&s.field(p.id,ServiceField)!="1"&&p.lastPlayed>newest){newest=p.lastPlayed;out.id=p.id;}
    return out;
}
std::string startBlocker(const pt::Store& s) {
#ifdef MUTANT_PLAYFLOW_BLOCKER
    (void)s;return {};
#else
    if(!s.error().empty())return "Your saves cannot be used right now: "+s.error()+" Nothing was changed and the game is not started.";
    if(!s.ok())return "Your playthroughs could not be read, so the game is not started. Close the launcher and start it again.";
    return {};
#endif
}

// ---- joining ----
Rules rulesOf(const strand::Policy& p) {
    Rules r;r.storySave=p.value("story_save");r.storyStart=p.value("story_start");
    if(r.storyStart.empty())r.storyStart="players";
    return r;
}
pt::Start effectiveStart(const Rules& r,pt::Start own,bool* hostDecides) {
    if(hostDecides)*hostDecides=false;
#ifndef MUTANT_PLAYFLOW_RULE
    if(r.storyStart!="players")if(auto s=pt::startFrom(r.storyStart)){if(hostDecides)*hostDecides=true;return *s;}
#endif
    return own;
}
pt::Offer offerOf(const Looked& l) {
    pt::Offer o;
#ifndef MUTANT_PLAYFLOW_OFFER
    if(!l.ok||l.meta.generation<=0||l.meta.size<=0)return o;
#else
    if(!l.ok)return o;
#endif
    o.present=true;
    o.host.known=true;o.host.title=l.meta.title;o.host.playSeconds=pt::playSecondsOfTitle(l.meta.title);o.host.savedAt=l.meta.created;
    return o;
}
Plan planJoin(const Rules& r,pt::Start own,bool hasOwn,const pt::Summary& mine,const std::string& lastTaken,const Looked& l) {
    Plan p;p.start=effectiveStart(r,own,&p.hostDecides);
    p.decision.mine=mine;
#ifndef MUTANT_PLAYFLOW_RULE_OFF
    if(r.storySave!="on"){p.decision.reason="This server does not keep a story save.";return p;}
#endif
    if(!l.ok){
        p.note="The host's story save could not be read ("+l.why+"), so you start from your own save.";
        p.decision.reason=p.note;return p;
    }
    auto offer=offerOf(l);
    p.decision=pt::decide(p.start,hasOwn,offer,lastTaken,mine);
    switch(p.decision.choice) {
    case pt::Choice::TakeHost:p.act=Plan::Take;break;
    case pt::Choice::Ask:p.act=Plan::Ask;break;
    case pt::Choice::WarnMineAhead:p.act=Plan::Warn;break;
    default:p.act=Plan::Mine;
    }
#ifndef MUTANT_PLAYFLOW_SERVER
    p.serverStory=offer.present&&p.start!=pt::Start::Mine;
#else
    p.serverStory=offer.present;
#endif
    // The host has no save on the server yet but plays the group's shared story (a New Game together): the joiner joins the group's playthrough
    // too, and starts it from nothing with the host. "Each our own story" (hostShared false) and a start rule of "my own always" keep the player's own.
#ifndef MUTANT_PLAYFLOW_NEWTOGETHER
    p.newTogether=!offer.present&&l.hostShared&&p.start!=pt::Start::Mine;
#else
    p.newTogether=!offer.present&&p.start!=pt::Start::Mine;
#endif
    if(p.newTogether){p.serverStory=true;p.note="The host has no save yet: you start the group's new story together.";}
#ifndef MUTANT_PLAYFLOW_AHEAD
    if(p.act==Plan::Mine&&p.start==pt::Start::HostFirst&&hasOwn&&offer.present&&p.decision.ahead==pt::Ahead::HostAhead)
        p.note="The host is further ahead than you (play time "+playTime(shownSeconds(offer.host))+"). You keep your own save; to take the host's, change When you join its server in Playthroughs.";
#endif
    if(p.act==Plan::Take&&p.decision.report)p.note="The host's save replaces your own, which was further ahead. Your own save is kept in the history.";
    return p;
}
std::string lastTakenOf(const pt::Store& s,const pt::Playthrough& p) {
#ifndef MUTANT_PLAYFLOW_TOGETHER_KEPT
    if(p.hostFingerprint.empty()&&!s.field(p.id,"new_together").empty())return "new-game-together";
#endif
    return p.hostFingerprint;
}
JoinerStory joinerStory(const Rules& r,const std::optional<pt::Playthrough>& active,const std::string& serverId) {
    JoinerStory out;
    if(!active||serverId.empty())return out;
#ifndef MUTANT_PLAYFLOW_JOINER_SERVER
    out.group=active->kind==pt::Kind::Shared&&active->serverId==serverId;
#else
    out.group=active->kind==pt::Kind::Shared;
#endif
#ifndef MUTANT_PLAYFLOW_JOINER_MINE
    out.shared=out.group&&effectiveStart(r,active->start)!=pt::Start::Mine;
#else
    out.shared=out.group;
#endif
    return out;
}
std::string askText(const Plan& p,const std::string& mineName,int64_t offset) {
    std::string out=p.decision.reason+"\n\n";
    out+="Your own save"+(mineName.empty()?std::string():" ("+mineName+")")+":\n"+saveLines(p.decision.mine,offset)+"\n\n";
    out+="The host's save:\n"+saveLines(p.decision.host,offset)+"\n\n";
    out+="Taking the host's save keeps your own in the history: Playthroughs, Undo last host save puts it back.";
    return out;
}
std::string serverStoryName(const std::string& serverName,const std::string& id,const std::vector<std::string>& existing) {
    std::string clean;   // markup and control characters out first, then the store's own cleaning, then at most 40 bytes on a character boundary
    for(unsigned char c:serverName){if(c<32||c==127||c=='<'||c=='>'||c=='&'||c=='"'||c=='`')continue;clean+=char(c);}
    clean=pt::Store::cleanName(clean);
    clean=unicode::cut(clean,40);
    while(!clean.empty()&&clean.back()==' ')clean.pop_back();
    auto lower=[](std::string v){for(auto& c:v)c=char(std::tolower(static_cast<unsigned char>(c)));return v;};
    auto taken=[&](const std::string& n){for(auto& e:existing)if(lower(e)==lower(n))return true;return false;};
    auto shortId=id.substr(0,6);
    if(clean.empty())return "Server "+shortId;
#ifndef MUTANT_PLAYFLOW_NAME_USED
    if(taken(clean))return clean+" ("+shortId+")";
#endif
    return clean;
}
std::string groupHash(uint32_t secret,const std::string& listedPrefix) {
    auto h=world::storysave::hash((listedPrefix.empty()?"group:"+std::to_string(secret):"listed:"+listedPrefix));
    return h.substr(0,32);
}
std::optional<pt::Playthrough> findShared(const pt::Store& store,const std::string& serverId,const std::string& hash,bool& mismatch,bool& adopt) {
    mismatch=adopt=false;std::optional<pt::Playthrough> other,blank;
    for(auto& p:store.list()) {
        if(p.kind!=pt::Kind::Shared||p.serverId!=serverId)continue;
        auto kept=store.field(p.id,"group_hash");
        if(kept==hash&&!kept.empty())return p;
        if(kept.empty()){if(!blank)blank=p;}
        else if(!other)other=p;
    }
    if(blank){adopt=true;return blank;}
#ifndef MUTANT_PLAYFLOW_SPOOF_FIND
    if(other){mismatch=true;return other;}
#endif
    return std::nullopt;
}

Joined enactJoin(pt::Store& store,const Plan& plan,Answer answer,const JoinTarget& target,Spoof spoof,
                 const std::function<bool(std::string&,std::string&)>& fetch) {
    const std::string& serverId=target.serverId;const saves::Account& account=target.account;
    Joined out;out.playthrough=store.active();
    if(auto why=startBlocker(store);!why.empty()){out.status=why;return out;}
    if(plan.serverStory&&store.busy()){out.status="The game is running, so your saves cannot be switched. Close the game and join again. Nothing was changed.";return out;}
    bool mismatch=false,adopt=false;
    auto find=[&]()->std::optional<pt::Playthrough>{
        auto p=findShared(store,serverId,target.hash,mismatch,adopt);
        if(p&&mismatch&&spoof==Spoof::StartNew)return std::nullopt;
        return p;};
    auto nameOf=[&](const std::string& id){auto p=store.get(id);return p?p->name:std::string();};
    try {
        if(!plan.serverStory||!pt::Store::validServerId(serverId)){out.start=true;return out;}   // the active playthrough carries on
        auto mine=find();
#ifndef MUTANT_PLAYFLOW_SPOOF
        if(mismatch&&spoof==Spoof::None){out.status="This server says it is a server you know, but its invite is not the one you joined with. Nothing was changed.";return out;}
#endif
        bool take=plan.act==Plan::Take||((plan.act==Plan::Ask||plan.act==Plan::Warn)&&answer==Answer::Take);
        if(!take&&(plan.act==Plan::Ask||plan.act==Plan::Warn)&&answer==Answer::Cancel){out.status="Not joined: you cancelled before the game started.";return out;}
        if(!take&&plan.newTogether&&!mine) {   // the group's new story with the host: its playthrough is made empty (the host's first save is the same story)
            std::vector<std::string> used;for(auto& p:store.list())used.push_back(p.name);
            const std::string before=store.active();std::string id;
            try {
                id=store.create(serverStoryName(target.serverName,serverId,used),pt::Kind::Shared,serverId,pt::Start::HostFirst);
                store.setField(id,"group_hash",target.hash);store.setField(id,"new_together","1");
                store.activate(id);store.refresh(id);
            } catch(...) {try{if(store.active()!=before)store.activate(before);}catch(const std::exception&){}throw;}
            out.status="You start the group's new story with the host in "+nameOf(id)+".";out.start=true;out.playthrough=id;return out;
        }
        if(!take) {   // continue with a save of the player's own
            if(mine&&(store.hasProgress(mine->id)||plan.act==Plan::Mine)) {
                if(store.active()!=mine->id)store.activate(mine->id);
                if(adopt)store.setField(mine->id,"group_hash",target.hash);
                out.status="Playing "+mine->name+" from your own save.";
            }
            out.start=true;out.playthrough=store.active();
            if(!out.status.empty())store.refresh(store.active());
            return out;
        }
        std::string bytes,why;
        if(!fetch||!fetch(bytes,why)){out.status=(target.from.empty()?"The host's save was not taken: ":"The group's save was not taken: ")+(why.empty()?std::string("it could not be downloaded."):why)+" Nothing was changed.";return out;}
        const std::string before=store.active();bool made=false;std::string id;
        try {
            if(mine)id=mine->id;
            else{
                std::vector<std::string> used;for(auto& p:store.list())used.push_back(p.name);
                id=store.create(serverStoryName(target.serverName,serverId,used),pt::Kind::Shared,serverId,pt::Start::HostFirst);made=true;
            }
            if(made||adopt)store.setField(id,"group_hash",target.hash);
            if(store.active()!=id)store.activate(id);
            auto r=store.takeHostSave(id,account,bytes);
            store.refresh(id);
            if(!target.from.empty())out.status="You go on from the save of "+target.from+"."+(r.moved?" Your earlier save is kept in its history.":"");
            else out.status=r.outcome==pt::TakeResult::Unchanged?"You already have the host's save in "+nameOf(id)+".":
                "You start from the host's save in "+nameOf(id)+"."+(r.moved?" Your earlier save is kept in its history.":"");
            out.start=true;out.playthrough=id;
        } catch(...) {
            try{if(store.active()!=before)store.activate(before);}catch(const std::exception&){}
            (void)made;throw;
        }
    } catch(const std::exception& e) {
        out.start=false;out.playthrough=store.active();
        out.status=std::string(e.what())+" The game is not started and your saves are as they were.";
    }
    return out;
}

// ---- sharing ----
bool settled(Shared s) {return s==Shared::Uploaded||s==Shared::Unchanged||s==Shared::RuleOff||s==Shared::NoSave;}
PublishResult publishRound(storysave::Publisher& pub,strand::Target t,const storysave::Fetch& fetch,const std::optional<saves::Checkpoint>& newest,
                           const std::filesystem::path& file,int64_t now,bool running,bool onExit,int64_t offset,const json::Value& coverage) {
    PublishResult r;
    auto fail=[&](const std::string& why){r.what=Shared::Failed;r.message="Shared story: your save could not be sent ("+why+"). The launcher tries again.";return r;};
    strand::Policy rules;auto fetched=strand::fetchPolicy(t,fetch,rules);
    if(fetched!=strand::Fetch::Ok)return fail(strand::fetchText(fetched));
#ifndef MUTANT_PLAYFLOW_RULE_OFF
    if(rules.value("story_save")!="on"){
        r.what=Shared::RuleOff;
        r.message="Shared story: this server's rules do not keep a story save, so your save is not shared. Server owner, Rules, Story save on shares it.";
        return r;
    }
#endif
    if(!newest){
#ifndef MUTANT_PLAYFLOW_NOSAVE
        r.what=Shared::NoSave;r.message="Shared story: you have no co-op save yet, so there is nothing to share. Play and save in the game: your newest save is shared then.";
#else
        r.what=Shared::Waiting;
#endif
        return r;
    }
    std::string why;if(!strand::identify(t,rules,now,why))return fail(why);
    storysave::Description d;if(!storysave::describe(t,fetch,d,why))return fail(why);
    bool covered=!coverage.isNull()&&rules.hostFinish;
#ifdef MUTANT_PLAYFLOW_HOST_COVERAGE
    covered=false;
#endif
#ifdef MUTANT_PLAYFLOW_HOST_OLD
    covered=!coverage.isNull();
#endif
    auto offer=covered?newest:pub.newestToPublish(*newest,file,d.save,now,running,onExit);
    if(covered&&d.finished&&d.finished->hash==world::storysave::hash(newest->bytes)&&d.finished->coverage.dump()==coverage.dump()){
        r.what=Shared::Unchanged;r.meta=*d.finished;return r;}
    if(!offer){
        if(world::storysave::hash(newest->bytes)==d.save.hash){
            r.what=Shared::Unchanged;r.meta=d.save;
            r.message="Shared story: the server has your newest save"+(d.save.title.empty()?std::string():" ("+d.save.title+")")+".";
        }
        return r;   // Waiting: the file is not stable yet, or the two minutes are not over
    }
    storysave::Meta m;
    if(!storysave::put(t,fetch,*offer,d.nextGeneration,m,why,covered?coverage:json::Value{}))return fail(why);
    if(covered&&m.coverage.dump()!=coverage.dump())return fail("The server did not keep the completed orders.");
    r.what=Shared::Uploaded;r.meta=m;
    r.message="Shared story: your newest save is on the server ("+(m.title.empty()?std::string("saved ")+dateText(now,offset):m.title+", "+dateText(now,offset))+").";
    return r;
}
}
