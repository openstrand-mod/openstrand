// The places that stay in the server's world (places.h): the homes of players and the hub. The list and the near ones are read in the background; what stands in them is one job more for
// whoever shows the scenery, the buildings, the signs and the people of a job (homesJob). One is made in the Strandbox and sent from its shelf "Save and share".
#include "runtime.h"
#include "creator.h"
#include "favours.h"
#include "passers.h"
#include "places.h"
#include <fstream>
#include <map>
#include <set>
namespace mod_runtime {
#ifndef _WIN32
#pragma GCC visibility push(hidden)
#endif
namespace {
constexpr uint64_t ListMs=20000,ListLateMs=120000,NearMs=2000,TakenMs=30000;constexpr size_t AskedAtOnce=2;   // Late: a server that has none is asked again so rarely
constexpr uint64_t WalksMs=60000,WalksLateMs=300000,WalkSentMs=240000;constexpr double WalksM=250,FoeM=60;   // the paths near him are asked for so often, or once he is so far from where he asked; his own is sent so rarely, and none beside an enemy
constexpr double Off=4;                                                        // he is set down so far in front of its middle
}
struct Runtime::Homes {
    int64_t serial=-1,most=0;bool known=false,hiddenRead=false,owner=false;uint64_t listAt=0,nearAt=0;
    std::vector<mod::places::Listed> all;std::map<std::string,std::pair<int64_t,mod::jobs::Job>> docs;std::map<std::string,uint64_t> asked;std::set<std::string> hidden;
    std::vector<std::string> shown;mod::jobs::Job merged;std::string key;
    std::string open;int64_t openVersion=0;uint64_t openDraft=0,sentDraft=0;                         // the one that lies open in the Strandbox, and in which draft; the draft that was sent
    // Whoever is on the way (passers.h).
    std::vector<mod::passers::Way> ways;std::vector<std::string> onWay;mod::passers::Trodden trodden;size_t passers=0;bool walked=true;uint64_t walksAt=0,sentAt=0,foesAt=0;bool foes=false;std::string cast;mod::jobs::Point askedAt;
    // What he takes along for somebody on the way (favours.h): asked at which path, for whom; it begins by itself once the job is there, and the server hears of it once it is done.
    struct Favour { std::string walk;mod::jobs::Point to;uint64_t at=0;bool went=false,told=false; };std::optional<Favour> favour;
    int64_t clock=0,late=0;                                                    // the server's time less this game's; how long its answer took
    const mod::places::Listed* find(const std::string& id) const {for(auto& p:all)if(p.id==id)return &p;return nullptr;}
};
const mod::jobs::Job* Runtime::homesJob() const {return homes&&!homes->merged.objects.empty()?&homes->merged:nullptr;}
const std::string& Runtime::homesKey() const {static const std::string none;return homes?homes->key:none;}
// He plays a job, or it is about to begin: what stands in the homes changes nothing about it.
bool Runtime::jobBusy() const {using S=mod::jobs::State;const auto* r=jobGlue?jobGlue->runner():nullptr;return r&&(r->state()==S::Running||r->state()==S::Held||r->state()==S::Suspended);}
int64_t Runtime::serverClock() const {return homes&&homes->clock?int64_t(mod::nowMs())+homes->clock:0;}
// The paths near him, and his own on foot, which others will meet somebody on: sent without his name.
void Runtime::tickPassers(uint64_t now){
    auto& v=*homes;const auto& p=cache.local.position;const mod::jobs::Point me{p[0],p[1],p[2]};
    if(now>=v.walksAt||(v.walked&&std::hypot(me.x-v.askedAt.x,me.z-v.askedAt.z)>WalksM&&now+WalksMs>=v.walksAt+5000)){
        v.walksAt=now+(v.walked?WalksMs:WalksLateMs);v.askedAt=me;v.late=int64_t(now);char b[120];std::snprintf(b,sizeof b,"?x=%.0f&z=%.0f&region=%u",me.x,me.z,gameArea);jobWorker->post({"walks","GET",std::string(api::Walks)+b,""});}
    if(!v.passers)return;
    if(now>=v.foesAt){v.foesAt=now+3000;v.foes=false;for(const auto& f:foesUp())v.foes|=std::hypot(f.at[0]-me.x,f.at[1]-me.z)<FoeM;}
    const auto* r=jobGlue?jobGlue->runner():nullptr;const bool plays=r&&(r->state()==mod::jobs::State::Running||r->state()==mod::jobs::State::Suspended);
    const bool foot=gameArea&&!inEvent&&!flyEditing&&!plays&&!v.foes&&!(cache.local.flags&ds::Vehicle)&&!localVehicle.riding&&!rider.riding();
    if(auto way=v.trodden.at(me,foot,now)){
        note(("PASSERS he walked a path of "+std::to_string(int(mod::passers::metres(*way)))+" m, "+std::to_string(way->size())+" points\n").c_str());
        bool there=false;for(auto& w:v.ways)there|=mod::passers::beside(*way,w.points);
        if(!there&&(!v.sentAt||now>=v.sentAt+WalkSentMs)){v.sentAt=now;v.walksAt=std::min(v.walksAt,now+4000);jobWorker->post({"walk-put","POST",api::WalkPut,mod::jobclient::walkText(gameArea,*way)});}}}
// He asked one of them whether he can take something along; true: it was one, and he did.
bool Runtime::favourAsk(const std::string& id,unsigned answer,uint64_t now){
    if(!homes||!jobGlue||answer!=mod::passers::FavourAnswer||id.size()<3||id.compare(id.size()-2,2,"/p")!=0)return false;
    auto& v=*homes;const auto walk=id.substr(0,id.size()-2);if(std::find(v.onWay.begin(),v.onWay.end(),walk)==v.onWay.end())return false;
    const auto say=[&](const std::string& t){if(finder)finder->say(t,now);note(("FAVOUR "+t+"\n").c_str());};
    using S=mod::jobs::State;if(const auto* r=jobGlue->runner();r&&r->state()!=S::Finished&&r->state()!=S::Failed&&r->state()!=S::Abandoned){say("You have a job already. Finish it first.");return true;}
    std::string who;for(auto& o:v.merged.objects)if(o.id==id)who=o.name;
    const auto& p=cache.local.position;const mod::jobs::Point me{p[0],p[1],p[2]};std::vector<mod::favours::Goal> goals;
    for(auto& x:v.all)if(!x.region||!gameArea||x.region==gameArea)goals.push_back({x.id,{x.at.x,x.at.y,x.at.z}});
    for(auto& w:v.ways)if(w.id!=walk&&w.points.size()>1&&(!w.region||!gameArea||w.region==gameArea)){goals.push_back({w.id+"a",w.points.front()});goals.push_back({w.id+"b",w.points.back()});}
    const uint64_t seed=now^(uint64_t(config.playerId)<<20);const auto goal=mod::favours::choose(goals,me,seed);
    if(!goal){say("Not today, but thank you for asking.");return true;}
    auto there=v.merged.objects;for(auto& w:v.ways)if(goal->id.size()==w.id.size()+1&&goal->id.compare(0,w.id.size(),w.id)==0)for(auto& o:mod::passers::walking({&w},serverClock()).objects)there.push_back(o);
    std::string why;if(!jobGlue->load(mod::jobs::canonical(mod::favours::parcel(who,me,*goal,seed,there)),"coop",jobFacts(),&why)){note(("FAVOUR not loaded: "+why+"\n").c_str());say("Not today, but thank you for asking.");return true;}
    v.favour=Homes::Favour{walk,goal->at,now,false,false};note(("FAVOUR from "+id+" to "+goal->id+", "+std::to_string(int(std::hypot(goal->at.x-me.x,goal->at.z-me.z)))+" m\n").c_str());return true;}
void Runtime::tickFavour(uint64_t now){
    auto& v=*homes;if(!v.favour)return;
    auto& f=*v.favour;const auto* r=jobGlue?jobGlue->runner():nullptr;using S=mod::jobs::State;
    if(!r||r->job().id!=mod::favours::JobId){if(now>f.at+3000)v.favour.reset();return;}
    if(!f.went&&r->state()==S::Ready){const auto no=jobGlue->go(now,false);f.went=no.empty();if(!f.went&&now>f.at+30000)v.favour.reset();return;}
    if(!f.told&&r->state()==S::Finished){f.told=true;char b[120];std::snprintf(b,sizeof b,",\"to\":[%.1f,%.1f]}",f.to.x,f.to.z);
        if(jobWorker)jobWorker->post({"favour","POST",api::Favour,"{\"walk\":"+::json::quote(f.walk)+b});note("FAVOUR done\n");v.favour.reset();}}
void Runtime::tickHomes(uint64_t now){
    if(!config.jobFinder||!jobWorker||!finder||!inWorldNow())return;
    if(!homes)homes=std::make_shared<Homes>();
    auto& v=*homes;
    if(!v.hiddenRead&&!modFolder.empty()){v.hiddenRead=true;std::ifstream f(modFolder/"hidden_homes.txt");for(std::string id;std::getline(f,id);)if(!id.empty()&&v.hidden.size()<1000)v.hidden.insert(id);}
    if(now>=v.listAt){v.listAt=now+(v.known||v.serial<0?ListMs:ListLateMs);jobWorker->post({"places","GET",std::string(api::Places)+"?since="+std::to_string(v.serial),""});}
    tickPassers(now);tickFavour(now);
    if((!v.known&&!v.passers)||now<v.nearAt)return;
    v.nearAt=now+NearMs;
    const auto& p=cache.local.position;const mod::jobs::Point me=flyEditing?worldPoint(flycamView.at):mod::jobs::Point{p[0],p[1],p[2]};
    for(auto& x:v.all)x.away=x.region&&gameArea&&x.region!=gameArea?-1:std::hypot(x.at.x-me.x,x.at.z-me.z);
    finder->homes(v.all,v.hidden);
    if(!v.open.empty()&&(!editor||!editor->active()||editor->draftSerial()!=v.openDraft))v.open.clear();
    std::vector<std::pair<std::string,const mod::jobs::Job*>> stand;std::vector<std::string> shown;std::string key;
    const auto* run=jobGlue?jobGlue->runner():nullptr;const auto* played=run&&!flyEditing?&run->job():nullptr;
    for(const auto* x:mod::places::near(v.all,me,gameArea,v.shown)){
        if(v.hidden.count(x->id)||x->id==v.open)continue;                      // (what is being changed stands there as his draft)
        shown.push_back(x->id);const auto d=v.docs.find(x->id);
        if(d==v.docs.end()||d->second.first!=x->version){auto& at=v.asked[x->id];size_t busy=0;for(auto& [id,t]:v.asked)busy+=t&&now<t+TakenMs&&id!=x->id;
            if((!at||now>=at+TakenMs)&&busy<AskedAtOnce){at=now;jobWorker->post({"place:"+x->id,"GET",std::string(api::Place)+"?id="+x->id,""});}}
        if(d!=v.docs.end()&&played&&mod::places::inTheWay(d->second.second,*played)){key+=x->id+" makes way ";continue;}   // (from the moment he has the job until it is put away)
        if(d!=v.docs.end()){stand.push_back({x->id,&d->second.second});key+=x->id+"."+std::to_string(d->second.first)+" ";}}
    v.shown=shown;
    // Whoever walks near him by now, by the server's clock.
    const auto onWay=mod::passers::near(v.ways,me,gameArea,v.onWay,v.passers);v.onWay.clear();for(const auto* w:onWay){v.onWay.push_back(w->id);key+=w->id+" ";}
    if(!onWay.empty())key+="turn "+std::to_string(serverClock()/mod::passers::TurnMs);
    mod::jobs::Job walks;if(key!=v.key&&!onWay.empty())walks=mod::passers::walking(onWay,serverClock());
    if(key==v.key)return;
    v.key=key;v.merged=mod::places::together(stand);
    for(auto& o:walks.objects)v.merged.objects.push_back(std::move(o));
    for(auto& w:walks.paths)v.merged.paths.push_back(std::move(w));
    for(auto i=v.docs.begin();i!=v.docs.end();)if(std::find(shown.begin(),shown.end(),i->first)==shown.end()&&v.docs.size()>32)i=v.docs.erase(i);else ++i;
    note(("HOMES "+std::to_string(stand.size())+" of "+std::to_string(v.all.size())+" here, "+std::to_string(v.merged.objects.size())+" things, "+std::to_string(onWay.size())+" on the way: "+key+"\n").c_str());}
// An answer about them; true: it was one.
bool Runtime::homesAnswer(const std::string& tag,const mod::jobclient::Answer& ans,uint64_t now){
    if(tag.rfind("place",0)!=0&&tag!="walks"&&tag!="walk-put"&&tag!="favour")return false;
    if(!homes)return true;
    if(tag=="walk-put"){if(ans.status!=200)note(("PASSERS his path was not taken: "+(ans.status?mod::jobclient::errorOf(ans.body):std::string("no answer"))+"\n").c_str());return true;}
    if(tag=="favour"){note(("FAVOUR server: "+std::to_string(ans.status)+" "+(ans.status==200?std::string():mod::jobclient::errorOf(ans.body))+"\n").c_str());return true;}
    if(tag=="walks"){
        auto& v=*homes;if(ans.status==404){v.walked=false;v.passers=0;v.ways.clear();v.nearAt=0;return true;}
        const auto a=ans.status==200?mod::jobclient::walksOf(ans.body):std::nullopt;if(!a)return true;
        // The answer is as old as it took to come: about half of that since the server wrote it. The quickest answer tells the time best.
        const int64_t took=std::max<int64_t>(0,int64_t(now)-v.late),is=a->now+took/2-int64_t(now);if(!v.clock||std::llabs(is-v.clock)>1500||took<=250)v.clock=is;
        if(!v.walked||(config.peopleOnWay&&(v.passers!=size_t(a->most)||v.ways.size()!=a->ways.size())))note(("PASSERS "+std::to_string(a->ways.size())+" paths near him, up to "+std::to_string(a->most)+" people\n").c_str());
        v.walked=true;v.passers=config.peopleOnWay?size_t(a->most):0;v.ways=v.passers?a->ways:std::vector<mod::passers::Way>();   // (switched off he only learns the server's time, which the people in the homes go by)
        v.nearAt=0;return true;}
    auto& v=*homes;const auto say=[&](const std::string& t,bool good){note(("HOMES "+t+"\n").c_str());if(flyEditing){flySay=t;flyGood=good;flySaidAt=now;flySayUntil=now+8000;}else if(finder)finder->say(t,now,good);};
    const auto no=[&]{return ans.status?mod::jobclient::errorOf(ans.body):std::string("no answer");};
    if(tag=="places"){
        if(ans.status==404){v.known=false;v.serial=0;v.all.clear();v.shown.clear();v.docs.clear();v.key.clear();v.merged={};finder->homes({},{});return true;}   // a server without
        if(ans.status!=200)return true;
        const auto a=mod::jobclient::placesOf(ans.body);if(!a)return true;
        if(!v.known)note(("HOMES this server keeps "+std::to_string(a->all.size())+" places, "+std::to_string(a->homes)+" for each player\n").c_str());
        v.known=true;v.serial=a->serial;v.most=a->homes;v.owner=a->owner;if(!a->same){v.all=a->all;v.nearAt=0;}
        return true;}
    if(tag=="place-put"){
        if(ans.status!=200){say(ans.status==404?"This server keeps no homes.":"It could not stay: "+no(),false);return true;}
        const auto p=mod::jobclient::placeOf(ans.body);if(!p){say("The server's answer cannot be read.",false);return true;}
        if(editor&&editor->active()&&editor->draftSerial()==v.sentDraft){v.open=p->id;v.openVersion=p->version;v.openDraft=v.sentDraft;}
        say("\""+p->name+"\" stays here now, for everyone",true);v.listAt=0;flyShelf(true);return true;}
    if(tag=="place-remove"){if(ans.status!=200)say("It could not be taken down: "+no(),false);else{say("It is gone.",true);v.open.clear();}v.listAt=0;return true;}
    if(tag.rfind("place-crew:",0)==0){const auto as=tag.substr(11);
        say(ans.status!=200?"That did not work: "+no()+".":as=="crew"?std::string("Your crew may build on it now."):as=="back"?std::string("It stands there as you left it."):std::string("Only you change it now."),ans.status==200);v.listAt=0;return true;}
    const auto id=tag.substr(tag.find(':')+1);const auto p=ans.status==200?mod::jobclient::placeOf(ans.body):std::nullopt;std::string why;std::optional<mod::places::Made> made;
    if(p)try{made=mod::places::read(json::parse(ans.body).get("job").dump(),p->metres,&why);}catch(const std::exception& e){why=e.what();}
    if(tag.rfind("place:",0)==0){
        if(made){v.docs[id]={p->version,std::move(made->job)};v.asked.erase(id);v.nearAt=0;}
        else note(("HOMES "+id+" cannot be shown: "+(p?why:no())+"\n").c_str());
        return true;}
    // place-open: to change it in the Strandbox.
    if(!made||!editor){say("It could not be opened: "+(p?why:no()),false);return true;}
    flySave();if(!editor->load(mod::jobs::canonical(made->job),&why,true)){say("It could not be opened: "+why,false);return true;}
    v.open=id;v.openVersion=p->version;v.openDraft=editor->draftSerial();v.nearAt=0;if(jobGlue&&jobGlue->runner())jobGlue->unload();
    flySay=p->mine?std::string("Your home: Save and share puts it into the world again"):"The home of "+(p->by.empty()?std::string("your crew"):p->by)+": Save and share puts it into the world again";flyGood=true;flySaidAt=now;flySayUntil=now+8000;
    const auto& s=editor->draft().start.at;mod::flycam::View at;at.at={s.x,s.z-28,s.y+24};at.yaw=0;at.pitch=0.7;flyResume=at;flyWanted=true;return true;}
// Which way he looks there: to the middle of what stands in it, once that is here.
std::optional<mod::jobs::Point> Runtime::homesLooksTo(const std::string& id) const {if(!homes)return std::nullopt;const auto d=homes->docs.find(id);return d==homes->docs.end()?std::nullopt:mod::jobs::looksTo(d->second.second);}
// To the middle of one of them; the finder takes him back.
void Runtime::homesGo(const mod::places::Listed& p,uint64_t now){
    const auto& at=cache.local.position;if(!finderFrom)finderFrom={at[0],at[2],at[1]};
    if(finder)finder->movedFrom(true);
    const double k=double(config.playerId%16)*0.392699;finderMove={{p.at.x+Off*std::cos(k),p.at.z+Off*std::sin(k),p.at.y},now,now+12000,0,true,p.id};flyUp=true;note(("HOMES to "+p.id+" "+p.name+"\n").c_str());}
// A portal that has no other in its place (places.h beyond): what is written over it, and through it. portal: PLACE/THING.
std::string Runtime::homesBeyond(const std::string& portal) const {
    if(!homes)return {};
    const auto* to=mod::places::beyond(homes->all,portal.substr(0,portal.find('/')),gameArea,serverClock(),[this](const std::string& id){return homes->hidden.count(id)>0;});return to?"Leads to "+to->name:std::string();}
void Runtime::homesThrough(const std::string& portal,uint64_t now){
    if(!homes||!finder)return;
    const auto from=portal.substr(0,portal.find('/'));const auto* to=mod::places::beyond(homes->all,from,gameArea,serverClock(),[this](const std::string& id){return homes->hidden.count(id)>0;});
    const auto* here=homes->find(from);const auto why=finderRun(now).why;const bool drives=(cache.local.flags&(ds::Vehicle|ds::Passenger))!=0;
    if(!to||drives||!why.empty()){finder->say(drives?"Get off your vehicle first.":!to?(here&&here->hub?"Nobody has a home on this part of the map yet.":"There is no hub on this part of the map yet."):why,now);return;}
    note(("PARTY through portal "+portal+" to another place\n").c_str());homesGo(*to,now);}
// What the finder wants with one of them.
void Runtime::homesDo(const mod::finder::Act& a,uint64_t now){
    if(!homes)return;
    auto& v=*homes;
    if(!a.home.empty())if(const auto* p=v.find(a.home)){
        const auto r=finderRun(now);if((p->region&&gameArea&&p->region!=gameArea)||!r.why.empty()){finder->say(r.why.empty()?"That is on another part of the map. Travel there first.":r.why,now);return;}
        homesGo(*p,now);}
    if(!a.change.empty()&&jobWorker){jobWorker->post({"place-open:"+a.change,"GET",std::string(api::Place)+"?id="+a.change,""});finder->say("Opening it...",now);}
    if(!a.down.empty()&&jobWorker)jobWorker->post({"place-remove","POST",api::PlaceRemove,"{\"id\":"+::json::quote(a.down)+"}"});
    if(!a.share.empty()&&jobWorker)jobWorker->post({"place-crew:"+a.shareAs,"POST",api::PlaceCrew,"{\"id\":"+::json::quote(a.share)+(a.shareAs=="back"?",\"back\":true}":a.shareAs=="crew"?",\"crew\":true}":",\"crew\":false}")});
    if(!a.hide.empty()){if(!v.hidden.erase(a.hide))v.hidden.insert(a.hide);
        v.nearAt=0;std::string text,why;for(auto& id:v.hidden)text+=id+"\n";if(!modFolder.empty()&&!common::replaceFile(modFolder/"hidden_homes.txt",text,why))note(("HOMES the hidden ones are not kept: "+why+"\n").c_str());}}
// The card in the Strandbox: whether what lies open may stay here, and as what.
mod::creator::Stay Runtime::homesStay() const {
    mod::creator::Stay s;if(!homes||!homes->known){s.why="Only on a server that keeps homes: the main server does";return s;}
    s.why.clear();s.owner=homes->owner;for(auto& p:homes->all)if(p.hub)s.hub=p.name;
    if(!homes->open.empty()&&editor&&editor->draftSerial()==homes->openDraft)if(const auto* p=homes->find(homes->open)){s.id=p->id;s.name=p->name;s.open=true;s.crews=!p->mine&&!p->hub;return s;}
    std::vector<const mod::places::Listed*> mine;for(auto& p:homes->all)if(p.mine&&!p.hub)mine.push_back(&p);
    if(homes->most==1&&mine.size()==1){s.id=mine[0]->id;s.name=mine[0]->name;}
    else if(int64_t(mine.size())>=homes->most&&!mine.empty())s.why="You have "+std::to_string(mine.size())+" homes already, the most here: change one, or take it down first";
    return s;}
void Runtime::homesPut(uint64_t now,bool hub){
    if(!homes||!editor)return;
    auto s=homesStay();std::string why;
    // The hub, which lies open or is made anew in the place of the one before.
    for(auto& p:homes->all)if(p.hub&&(hub||(s.open&&s.id==p.id))){hub=true;s.why.clear();s.id=p.mine?p.id:"";}
    if(hub&&!homes->owner)s.why="Only the server's owner makes its hub";else if(hub){s.why.clear();bool is=false;for(auto& p:homes->all)is|=p.hub;if(!is)s.id.clear();}
    const auto made=mod::places::of(editor->draft(),hub?mod::places::HubMetres:mod::places::HomeMetres,&why);
    const auto say=[&](const std::string& t,bool good){flySay=t;flyGood=good;flySaidAt=now;flySayUntil=now+8000;};
    if(!s.why.empty()||!made||!jobWorker){say(!s.why.empty()?s.why:why,false);return;}
    homes->sentDraft=editor->draftSerial();
    say(made->left?"Asking the server... "+std::to_string(made->left)+" things only work in a job and stay out of it":std::string("Asking the server..."),true);
    note(("HOMES sends "+made->job.name+", "+std::to_string(made->job.objects.size())+" things, "+std::to_string(made->left)+" left out"+(s.id.empty()?"":", in the place of "+s.id)+(hub?", as the hub":"")+"\n").c_str());
    jobWorker->post({"place-put","POST",api::PlacePut,"{\"job\":"+mod::jobs::canonical(made->job)+(s.id.empty()?"":",\"id\":"+::json::quote(s.id))+(s.open&&s.id==homes->open&&homes->openVersion>0?",\"version\":"+std::to_string(homes->openVersion):std::string())+(hub?",\"hub\":true":"")+"}"});}
#ifndef _WIN32
#pragma GCC visibility pop
#endif
}
