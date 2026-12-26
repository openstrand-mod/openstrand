#include "finder.h"
#include "../common/utf8.h"
#include "../core/broadcast.h"
#include "icons.h"
#include "jobs.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
namespace mod::finder {
namespace {
constexpr uint32_t Ice=0xffffe08b,Amber=0xff5ccfff,Coral=0xff787aff,Green=0xff9ae98c,Violet=0xffff9cc4,Grey=0xffc6baa9,Mint=0xffc4e36f;   // 0xAABBGGRR
constexpr size_t CardsMost=200;
enum Shelf : size_t { Now=0,People,Matches,Deliveries,Fights,All,Homes,Porters,Crews,Shelves };
bool has(const std::vector<std::string>& v,const char* x){return std::find(v.begin(),v.end(),x)!=v.end();}
bool fight(const jobclient::Listed& j){return j.tier=="boss"||j.tier=="enemies"||!j.traps.empty();}
int64_t liked(const jobclient::Listed& j){return j.runs+3*j.likes;}
std::string lower(const std::string& s){return unicode::small(s);}
std::string far(double m){char b[24];if(m<1000)std::snprintf(b,sizeof b,"%.0f m",m);else std::snprintf(b,sizeof b,"%.1f km",m/1000);return b;}
std::string count(int64_t n,const char* one,const char* more){return std::to_string(n)+" "+(n==1?one:more);}
// Why he cannot go to someone now.
std::string whyNot(const travel::Here& h){
    return h.why=="rule"?"Going to other players is off on this server.":h.why=="friends"?"On this server you can only go to friends. Add each other under Friends in the launcher.":h.why=="region"?h.name+" is on another part of the map. Travel there first.":
        h.why=="you"?"Not now: get off your vehicle, put your cargo down, and wait until a scene is over.":h.why=="busy"?h.name+" is busy right now: in a scene, in a private room or on the way. Try again in a moment.":"";}
std::string grouped(int64_t n){std::string s=std::to_string(n);for(int i=int(s.size())-3;i>0;i-=3)s.insert(size_t(i),",");return s;}   // 15,165
std::string when(uint64_t ms){const auto s=(ms+999)/1000;return s>=600?"in "+std::to_string((s+30)/60)+" min":"in "+route::clock(s*1000).substr(0,4);}   // "in 12 min", "in 4:20"
std::string soon(int64_t seconds){const auto h=std::max<int64_t>(1,(seconds+3599)/3600);return h>48?"in "+std::to_string(h/24)+" days":"in "+count(h,"hour","hours");}
// Why he may not play this one by himself yet.
std::string trimmed(std::string s){while(!s.empty()&&s.back()==' ')s.pop_back();return s;}
// A name for a crew that nobody has to type (a controller has no letters).
std::string crewName(uint64_t n){constexpr const char* const First[]={"Night","Iron","Golden","Silent","Northern","Red","Last","Wandering","Quiet","Stubborn"},* const Then[]={"Couriers","Runners","Lanterns","Cranes","Otters","Comets","Boots","Ravens","Beacons"};return std::string(First[n%std::size(First)])+" "+Then[(n/std::size(First)+n)%std::size(Then)];}
std::string crewCall(const char* what,uint64_t crew=0,uint64_t who=0){return std::string("{\"do\":\"")+what+"\""+(crew?",\"id\":"+std::to_string(crew):std::string())+(who?",\"who\":\""+std::to_string(who)+"\"":std::string())+"}";}
std::string whyLocked(const jobclient::Listed& j){return j.locked=="faction"?"This one is only for "+std::string(j.side>=0?factions::Sides[size_t(j.side)].name:"another side")+".":"This one opens after "+(j.afterName.empty()?std::string("another job"):j.afterName)+".";}
std::string medalText(const porterlevel::Won& m){return std::string(m.medal->name)+", "+porterlevel::gradeName(m.grade);}   // "On foot, gold"
std::string modeWord(const std::string& m){return m=="hostile"?"Hostile match":m=="race"?"Against each other":"Together";}
}
void Finder::jobs(std::vector<jobclient::Listed> v){
    std::stable_sort(v.begin(),v.end(),[](const jobclient::Listed& a,const jobclient::Listed& b){return a.today!=b.today?a.today:liked(a)!=liked(b)?liked(a)>liked(b):a.published>b.published;});
    for(auto& n:v)if(n.locked.empty()&&!n.after.empty())for(auto& o:jobs_)if(o.id==n.id&&o.locked=="after")reached_.push_back("Open now: "+n.name);   // the next of a quest line
    jobs_=std::move(v);
    if(link_.empty())return;
    size_t i=0;for(auto& j:jobs_){if(j.id==link_){shown_=true;shelf_=All;card_=i;search_.clear();link_.clear();return;}++i;}
    say_="The job of that link is not on this server any more.";sayUntil_=UINT64_MAX;link_.clear();
}
void Finder::show(const std::string& id){link_=id;}
std::string Finder::board(const std::string& what,uint64_t now) const {
    const auto say=[&](const std::string& t){return words_?words_(t):t;};
    if(what=="players here")return say(count(int64_t(std::max(here_.size()+1,standing_?standing_->here.size():0)),"player","players")+" here");
    if(what=="next event")return event_&&now<event_->at?event_->name+"|"+say(when(event_->at-now)):say("No event is planned");
    if(what=="the crews"){std::string t;if(crews_)for(size_t i=0;i<crews_->rows.size()&&i<3;++i)t+=(i?"|":"")+std::to_string(i+1)+".  "+crews_->rows[i].name+"  "+std::to_string(crews_->rows[i].points);return t.empty()?say("No crews yet"):t;}
    if(what=="the sides"){std::string t;if(week_&&week_->sided)for(size_t i=0;i<factions::Count;++i)t+=(i?"|":"")+say(factions::Sides[i].name)+"  "+std::to_string(week_->sides[i].first);return t.empty()?say("No sides here"):t;}
    if(what=="the land"){if(land_<0)return say("Nobody's land");const int s=holds(land_);return say(lands::All[size_t(land_)].name)+"|"+say(s<0?std::string("Held by nobody yet"):std::string("Held by ")+factions::Sides[size_t(s)].name);}
    if(what=="the goal"){if(!week_||!week_->goal.target)return say("No goal here");const auto& g=week_->goal;return say("Everyone together")+"|"+(g.met?say("Reached"):say(grouped(g.points)+" of "+grouped(g.target)+" points"));}
    if(what!="porters of the week")return {};
    std::string t=say("Porters of the week");if(week_)for(size_t i=0;i<week_->rows.size()&&i<2;++i)t+="|"+std::to_string(i+1)+".  "+week_->rows[i].name+"  "+std::to_string(week_->rows[i].points);
    return t;}
// Land counts as entered once he has been in it for a while: whoever walks along the edge is not told again and again.
void Finder::stands(unsigned region,const jobs::Point& at,uint64_t now){
    const int l=lands::at(region,at.x,at.z);
    if(l!=land_){land_=l;landAt_=now;}
#ifndef MUTANT_LAND_EDGE
    if(l<0||l==told_||now<landAt_+LandMs||holds(l)<0)return;
#else
    if(l<0||l==told_||holds(l)<0)return;
#endif
    told_=l;landUntil_=now+SayMs;}
void Finder::asking(const std::vector<jobclient::Asking>& v,uint64_t now){
    for(auto i=wants_.begin();i!=wants_.end();){bool there=!i->second.team;for(auto& a:v)there|=(a.team!=0)==(i->second.team!=0)&&a.player==i->first;there|=!i->second.team&&now<i->second.at+5000;if(there)++i;else i=wants_.erase(i);}   // a run that is over, a wish that is no more (one just heard is not in the list yet)
    for(auto& a:v){if(a.player==self_||a.ago<0||a.ago*1000>=int64_t(AskMs)||(a.team&&playedOut(a,now)))continue;
        if(a.team){auto& w=wants_[a.player];const uint64_t began=now-std::min(now,uint64_t(a.since)*1000);const bool seen=w.digest==a.digest&&w.team==a.team&&began<=w.began+5000;   // or begun again since
            w={a.name,a.digest,a.mode,now,seen&&w.no,false,a.team,seen?std::min(w.began,began):began,a.players};continue;}
        auto& w=wants_[a.player];const uint64_t at=now-std::min(now,uint64_t(a.ago)*1000);
        if(w.digest!=a.digest)w={a.name,a.digest,a.mode,at,false,a.event};
        else{w.name=a.name;w.mode=a.mode;w.at=std::max(w.at,at);}}
}
// The server lists a run for a while after its last word: the match he has just played would be the first thing he is offered, as one under way.
// The same player beginning the same job again has the same number, so it counts when it began: a new one is offered.
bool Finder::playedOut(const jobclient::Asking& a,uint64_t now) const {
    const auto i=done_.find(a.team);return i!=done_.end()&&now<=i->second+uint64_t(std::max<int64_t>(0,a.since))*1000;
}
void Finder::saw(const Run& r,uint64_t now){
    if(r.is!=Run::Is::Over){overAt_=0;return;}
    if(overAt_)return;
    overAt_=now;if(!r.team)return;
    if(done_.size()>=64)done_.clear();
    done_[r.team]=now;for(auto i=wants_.begin();i!=wants_.end();)i=i->second.team==r.team?wants_.erase(i):std::next(i);
}
bool Finder::heard(uint64_t player,uint32_t digest,uint64_t now){
    if(player==self_)return false;
    auto i=wants_.find(player);
    if(i==wants_.end()||i->second.digest!=digest){if(now<readAt_)return false;readAt_=now+5000;return true;}
    i->second.at=now;return false;
}
const jobclient::Listed* Finder::byDigest(uint32_t d) const {for(auto& j:jobs_)if(j.digest.size()>=8&&jobs::digest32(j.digest)==d)return &j;return nullptr;}
std::pair<const Finder::Want*,const jobclient::Listed*> Finder::newest(uint64_t now) const {
    std::pair<const Want*,const jobclient::Listed*> best{};
    for(auto& [id,w]:wants_)if(!w.team&&!w.no&&now<w.at+AskMs&&(!best.first||w.at>best.first->at))if(auto* j=byDigest(w.digest))best={&w,j};
    return best;}
std::string Finder::modeOf(const jobclient::Listed& j) const {
    auto i=mode_.find(j.id);if(i!=mode_.end()&&has(j.modes,i->second.c_str()))return i->second;
    // The document lists its modes in a fixed order, not by what its maker wants first. A job is a convoy unless he says otherwise, so one that
    // has a race, or a hostile race, is meant as that.
    for(const char* m:{"hostile","race","coop"})if(has(j.modes,m))return m;
    return "coop";}
std::vector<Finder::Item> Finder::items(const Run& run,uint64_t now) const {
    std::vector<Item> v;const std::string q=lower(search_);
    if(about_){static const char* const him[]={"quiet","words","play","back"},* const job[]={"words","broken","back"};
        auto add=[&](const char* c){Item i;i.is=Item::Is::Choice;i.choice=c;v.push_back(i);};
        if(about_->side>=0){for(auto c:{"leave side","back"})add(c);return v;}
        if(about_->naming){auto word=[&](std::string w){Item i;i.is=Item::Is::Named;i.word=std::move(w);v.push_back(i);};
            word(trimmed(typed_));for(size_t n=0;n<3;++n)word(crewName(self_+n*7+openedAt_/1000));add("back");return v;}
        if(about_->crew){const bool his=crews_&&crews_->mine&&crews_->mine->id==about_->crew;
            if(his&&crews_->leads)add(crews_->mine->open?"crew closed":"crew open");
            if(his)add("leave crew");else{if(!about_->mine)add("no thanks");add("crew words");}
            add("back");return v;}
        if(about_->mate){if(crews_&&crews_->leads&&about_->player!=self_)add("send away");add("back");return v;}
        if(!about_->home.empty()){const places::Listed* h=nullptr;for(auto& x:homes_)if(x.id==about_->home)h=&x;
            if(about_->mine){add("change");if(h&&!h->last.empty())add("as it was");if(h&&(h->crew||(crews_&&crews_->mine)))add(h->crew?"mine alone":"crew builds");add("down");}
            else{if(h&&h->may)add("change");add("hide");}
            add("back");return v;}
        if(about_->player){if(crews_&&crews_->mine&&std::none_of(crews_->mates.begin(),crews_->mates.end(),[&](auto& m){return m.id==about_->player;}))add("ask along");for(auto c:him)add(c);}else for(auto c:job)add(c);
        return v;}
    if(q.empty()&&shelf_==Now){
        std::map<const jobclient::Listed*,Item> by;std::vector<const jobclient::Listed*> order;
        for(auto& [id,w]:wants_)if(now<w.at+AskMs)if(auto* j=byDigest(w.digest)){auto& i=by[j];if(!i.job)order.push_back(j);i.job=j;if(!i.want||(i.want->team&&!w.team)||(bool(i.want->team)==bool(w.team)&&w.at>i.want->at))i.want=&w;i.wants+=w.team?0:1;}   // who only wants to begin comes before a run under way
        for(auto* j:order)v.push_back(by[j]);
        const jobclient::Listed* last=nullptr;for(auto& j:jobs_)if(j.id==last_.first)last=&j;
        const bool over=run.is==Run::Is::Over&&last,open=run.is!=Run::Is::Starting&&run.is!=Run::Is::Running;
        if(event_&&now<event_->at){Item i;i.is=Item::Is::Event;v.push_back(i);}
        if(crews_){for(auto& c:crews_->invites){Item i;i.is=Item::Is::Crew;i.crew=&c;v.push_back(i);}for(auto& a:crews_->asks){Item i;i.is=Item::Is::Asks;i.asks=&a;v.push_back(i);}}   // somebody waits for an answer
        if(open&&!homes_.empty()&&homes_.front().hub&&!(homes_.front().away>=0&&homes_.front().away<HereMetres)){Item i;i.is=Item::Is::Home;i.home=&homes_.front();v.push_back(i);}   // the hub, for whoever has no plan and is not in it
        if(over)if(const auto* n=next()){Item i;i.job=n;v.push_back(i);}   // the quest line goes on
        if(over){v.push_back({Item::Is::Again,last,nullptr,0,nullptr});if(!last->trial&&!liked_.count(last->id))v.push_back({Item::Is::Like,last,nullptr,0,nullptr});}   // what the key said comes next
        if(open&&!build_.empty())for(auto& r:rooms_)v.push_back({Item::Is::Along,nullptr,nullptr,0,&r});   // somebody who waits for others, before what is there all day
        if(open)for(auto& j:jobs_)if(j.today&&!by.count(&j)&&!(over&&(&j==last||&j==next()))){Item i;i.job=&j;v.push_back(i);}   // always something to do
        if(open&&last&&!last->trial&&!build_.empty())v.push_back({Item::Is::Build,last,nullptr,0,nullptr});
        if(open&&came_!=Came::Deliver&&week_&&week_->sided&&standing_&&standing_->me&&standing_->his.side<0){Item i;i.is=Item::Is::Pick;v.push_back(i);}
        if(run.is!=Run::Is::None&&run.is!=Run::Is::Over)v.push_back({Item::Is::Leave,nullptr,nullptr,0,nullptr});
        if(canGoBack_&&run.is!=Run::Is::Running&&run.is!=Run::Is::Starting)v.push_back({Item::Is::GoBack,nullptr,nullptr,0,nullptr});
        return v;}
    if(q.empty()&&shelf_==People){for(auto& h:here_){Item i;i.is=Item::Is::Person;i.person=&h;v.push_back(i);}return v;}
    if(q.empty()&&shelf_==Homes){for(auto& h:homes_)if(v.size()<CardsMost){Item i;i.is=Item::Is::Home;i.home=&h;v.push_back(i);}return v;}
    if(q.empty()&&shelf_==Crews){if(!crews_)return v;
        const auto add=[&](const jobclient::Crew& c){Item i;i.is=Item::Is::Crew;i.crew=&c;v.push_back(i);};
        if(crews_->mine){add(*crews_->mine);for(auto& a:crews_->asks){Item i;i.is=Item::Is::Asks;i.asks=&a;v.push_back(i);}for(auto& m:crews_->mates)if(m.id!=self_&&v.size()<CardsMost){Item i;i.is=Item::Is::Mate;i.mate=&m;v.push_back(i);}}
        else{for(auto& c:crews_->invites)add(c);Item i;i.is=Item::Is::Begin;v.push_back(i);}
        const auto shown=[&](uint64_t id){return (crews_->mine&&crews_->mine->id==id)||std::any_of(crews_->invites.begin(),crews_->invites.end(),[&](auto& c){return !crews_->mine&&c.id==id;});};
        for(auto& c:crews_->rows)if(!shown(c.id))add(c);
        return v;}
    if(q.empty()&&shelf_==Porters){
        if(standing_&&standing_->me){Item i;i.is=Item::Is::Me;v.push_back(i);}
        if(week_&&week_->sided&&standing_&&standing_->me){const int his=standing_->his.side;   // his own side first
            for(int n=-1;n<int(factions::Count);++n){const int s=n<0?his:n;if(s<0||(n>=0&&n==his))continue;Item i;i.is=Item::Is::Side;i.side=s;v.push_back(i);}}
        if(week_&&week_->goal.target){Item i;i.is=Item::Is::Goal;v.push_back(i);}
        if(week_)for(auto& p:week_->rows){Item i;i.is=Item::Is::Porter;i.porter=&p;v.push_back(i);}
        if(standing_)for(auto& p:standing_->best){Item i;i.is=Item::Is::Ever;i.porter=&p;v.push_back(i);}
        return v;}
    for(auto& j:jobs_){
        if(j.trial)continue;   // a draft: only under Right now, while its maker asks
        if(!q.empty()){if(lower(j.name+" "+j.text+" "+j.author).find(q)==std::string::npos&&!(words_&&lower(words_(j.name)+" "+words_(j.text)).find(q)!=std::string::npos))continue;}
        else if((shelf_==Matches&&!j.match)||(shelf_==Deliveries&&(j.match||fight(j)))||(shelf_==Fights&&!fight(j)))continue;
        Item i;i.job=&j;for(auto& [id,w]:wants_)if(now<w.at+AskMs&&byDigest(w.digest)==&j){if(!i.want||i.want->team)i.want=&w;i.wants+=w.team?0:1;}
        v.push_back(i);if(v.size()>=CardsMost)break;}
    return v;
}
Act Finder::load(const jobclient::Listed& j,const std::string& mode){Act a;last_={j.id,mode};a.line="fetch "+j.id+" "+mode;shown_=false;search_.clear();return a;}
const Finder::Want* Finder::underWay(const Run& run,uint64_t now) const {
    if(run.is!=Run::Is::Ready||run.here||!run.digest)return nullptr;
    for(auto& [id,w]:wants_)if(w.team&&w.digest==run.digest&&now<w.at+AskMs)return &w;
    return nullptr;}
bool Finder::eventNear(uint64_t now) const {   // told now: for a while five minutes before, and at the end
    if(!event_||now>=event_->at)return false;
    const auto left=event_->at-now;return left<=EventSoonMs||(left<=EventNearMs&&left>EventNearMs-AskMs);}
Act Finder::signUp(uint64_t now){
    Act a;if(!event_)return a;
    auto& e=*event_;e.me=!e.me;a.event=e.start;a.comes=e.me;e.signedUp=e.me?e.signedUp+1:e.signedUp?e.signedUp-1:0;eventTaken_=0;
    say(e.me?"You are signed up. Shortly before it begins you are taken there.":"You are not on the list any more.",now,true);return a;}
Act Finder::eventStep(const Run& run,uint64_t now){
    using Is=Run::Is;Act a;if(!event_||!event_->me)return a;
    const auto& e=*event_;const bool his=run.digest&&run.digest==jobs::digest32(e.digest);
    if(now+EventAheadMs<e.at||run.is==Is::Starting||run.is==Is::Running)return a;
    if(eventTaken_!=e.start&&now<e.at+EventAheadMs){eventTaken_=e.start;
        if(!his){goWhenLoaded_=true;join_.reset();shown_=false;search_.clear();last_={e.id,e.mode};a.line="fetch "+e.id+" "+e.mode;}else if(run.is==Is::Loaded)a.go=true;
        say(e.name+" begins soon.",now,true);return a;}
    if(!his||run.is!=Is::Ready||now<e.at||now<eventGo_)return a;
    size_t turn=0;while(turn<e.who.size()&&e.who[turn].first!=self_)++turn;
    if(now<e.at+turn*EventTurnMs)return a;
    eventGo_=now+10000;a.line="go";return a;}
bool Finder::acts(const Run& run,uint64_t now) const {
    using Is=Run::Is;if(shown_)return false;
    if(run.is==Is::Loaded||run.is==Is::Ready||run.is==Is::Starting||underWay(run,now))return true;
    return run.is!=Is::Running&&came_!=Came::Deliver&&((event_&&eventNear(now)&&!event_->me)||newest(now).first);}
Act Finder::list(const Run& run,uint64_t now){
    Act a;if(!firstAt_)firstAt_=now;if(shown_)return a;
    open(now);a.refresh=true;{const auto v=items(run,now);if(std::all_of(v.begin(),v.end(),[&](const Item& i){return i.is==Item::Is::Pick||(i.is==Item::Is::Job&&(!i.want||came_==Came::Deliver));}))shelf_=came_==Came::Deliver?Deliveries:came_==Came::People&&(!here_.empty()||jobs_.empty())?People:All;}   // nobody asks: everything, the job of the day first
    return a;}
Act Finder::press(const Run& run,uint64_t now){
    using Is=Run::Is;Act a;
    if(!firstAt_)firstAt_=now;
    if(shown_){close();return a;}
    if(run.is==Is::Loaded){
        if(run.metres<=GoMetres){say("The start is right here: "+far(run.metres)+" away. Walk to the marker.",now);return a;}
        if(!run.reachable||!run.why.empty()){say(run.reachable?run.why:"That job is on another part of the map. Travel there first.",now);return a;}
        a.go=true;return a;}
    if(const auto* w=underWay(run,now)){join_={w->team,w->began};return a;}
    if(run.is==Is::Ready){a.line="go";return a;}
    if(run.is==Is::Starting)return a;
    if(run.is!=Is::Running&&came_!=Came::Deliver&&!newest(now).first&&eventNear(now)&&!event_->me)return signUp(now);
    if(run.is!=Is::Running&&came_!=Came::Deliver)
        if(const auto [w,j]=newest(now);w){goWhenLoaded_=true;join_.reset();return load(*j,w->mode.empty()?modeOf(*j):w->mode);}
    return list(run,now);}
Act Finder::key(Key k,const Run& run,uint64_t now){
    Act a;if(!shown_)return a;
    constexpr size_t Columns=4;auto v=items(run,now);const size_t n=v.size();if(card_>=n)card_=n?n-1:0;
    if(about_&&about_->naming&&k==Key::Erase&&!typed_.empty()){typed_=unicode::cut(typed_,typed_.size()-1);return a;}
    if(about_&&(k==Key::Back||k==Key::Erase)){card_=about_->card;about_.reset();return a;}
    if(about_&&(k==Key::PageUp||k==Key::PageDown||(k==Key::Left&&!card_)||(k==Key::Right&&card_+1>=n)))return a;   // one step back first
    switch(k){
    case Key::Back:if(!search_.empty()){search_.clear();card_=0;}else shown_=false;break;
    case Key::Erase:if(!search_.empty()){search_=unicode::cut(search_,search_.size()-1);card_=0;}break;   // a whole last character
    case Key::More:
        if(!about_&&n&&v[card_].is==Item::Is::Person)about_=About{v[card_].person->id,"",v[card_].person->name,card_};
        else if(!about_&&n&&v[card_].is==Item::Is::Home&&!v[card_].home->hub){about_=About{0,"",v[card_].home->name,card_,v[card_].home->id,v[card_].home->mine};}
        else if(!about_&&n&&v[card_].is==Item::Is::Side&&standing_&&v[card_].side==standing_->his.side){about_=About{0,"",factions::Sides[size_t(v[card_].side)].name,card_};about_->side=v[card_].side;}
        else if(!about_&&n&&v[card_].is==Item::Is::Crew){const auto& c=*v[card_].crew;about_=About{0,"",c.name,card_};about_->crew=c.id;about_->player=0;about_->mine=c.by.empty();}   // mine: nobody asked him along into it
        else if(!about_&&n&&v[card_].is==Item::Is::Mate&&crews_->leads){about_=About{v[card_].mate->id,"",v[card_].mate->name,card_};about_->mate=true;}
        else if(!about_&&n&&v[card_].is==Item::Is::Asks){a.crew=crewCall("refuse",0,v[card_].asks->first);crewSaid_="They are not taken into your crew.";break;}
        else if(!about_&&n&&v[card_].is==Item::Is::Job&&!v[card_].job->trial)about_=About{0,v[card_].job->id,v[card_].job->name,card_};
        else break;
        card_=0;break;
    case Key::PageUp:search_.clear();shelf_=(shelf_+shelves()-1)%shelves();card_=0;break;
    case Key::PageDown:search_.clear();shelf_=(shelf_+1)%shelves();card_=0;break;
    case Key::Left:if(n&&card_%Columns)--card_;else{search_.clear();shelf_=(shelf_+shelves()-1)%shelves();card_=0;}break;
    case Key::Right:if(n&&card_%Columns<Columns-1&&card_+1<n)++card_;else{search_.clear();shelf_=(shelf_+1)%shelves();card_=0;}break;
    case Key::Up:if(card_>=Columns)card_-=Columns;break;
    case Key::Down:if(card_+Columns<n)card_+=Columns;else if(n&&card_/Columns<(n-1)/Columns)card_=n-1;break;
    case Key::Enter:{
        if(!n)break;const auto& i=v[card_];
        if(i.is==Item::Is::Choice){
            const About it=*about_;const std::string c=i.choice;about_.reset();card_=it.card;
            if(it.crew||it.mate||c=="ask along"){
                if(c=="leave crew"){a.crew=crewCall("leave");crewSaid_="You belong to no crew now.";card_=0;}
                else if(c=="crew open"||c=="crew closed"){a.crew=crewCall(c=="crew open"?"open":"closed");crewSaid_=c=="crew open"?"Anybody may join your crew now.":"Whoever wants to join has to ask now.";}
                else if(c=="no thanks"){a.crew=crewCall("no",it.crew);crewSaid_="They are told nothing.";card_=0;}
                else if(c=="send away"){a.crew=crewCall("out",0,it.player);crewSaid_=it.name+" is not in your crew any more.";}
                else if(c=="ask along"){a.crew=crewCall("invite",0,it.player);crewSaid_=it.name+" is asked into your crew.";}
                else if(c=="crew words"){if(crews_)for(auto& r:crews_->rows)if(r.id==it.crew&&r.lead)a.report="{\"player\":\""+std::to_string(r.lead)+"\",\"why\":\"words\"}";if(!a.report.empty())say("Telling the owner of this server...",now,true);}
                break;}
            if(it.side>=0){if(c!="back"){a.side="none";leaves_=true;say("Leaving that side...",now);}break;}
            if(!it.home.empty()){if(c=="change"){a.change=it.home;shown_=false;}else if(c=="down"){a.down=it.home;say("Taking it down...",now);}else if(c=="as it was"||c=="crew builds"||c=="mine alone"){a.share=it.home;a.shareAs=c=="as it was"?"back":c=="crew builds"?"crew":"alone";say("Asking the server...",now);}else if(c=="hide"){a.hide=it.home;say(hidden_.count(it.home)?"You see "+it.name+" again.":it.name+" is not shown in your game any more.",now,true);}break;}
            if(c=="quiet"){a.quiet=it.player;a.name=it.name;say(quiet_.count(it.player)?"You hear "+it.name+" again.":it.name+" is silent for you now.",now,true);}
            else if(c!="back"){a.report=it.player?"{\"player\":\""+std::to_string(it.player)+"\",\"why\":\""+c+"\"}":"{\"job\":\""+it.job+"\",\"why\":\""+c+"\"}";say("Telling the owner of this server...",now,true);}   // a server's job id: letters and digits
            break;}
        if(i.is==Item::Is::Porter||i.is==Item::Is::Me||i.is==Item::Is::Ever||i.is==Item::Is::Goal){shelf_=All;card_=0;break;}
        if(i.is==Item::Is::Pick){shelf_=Porters;card_=standing_&&standing_->me?1:0;break;}
        if(i.is==Item::Is::Begin){about_=About{0,"","A crew of your own",card_};about_->naming=true;typed_.clear();card_=0;break;}
        if(i.is==Item::Is::Named){
            if(unicode::characters(i.word)<3){say("Type its name: 3 letters at least. Or take one of these.",now);break;}
            a.crew="{\"do\":\"make\",\"name\":"+json::quote(i.word)+"}";crewSaid_="Your crew: "+i.word+". Its mark is on your name for everyone.";about_.reset();typed_.clear();shelf_=Crews;card_=0;break;}
        if(i.is==Item::Is::Asks){a.crew=crewCall("take",0,i.asks->first);crewSaid_=i.asks->second+" is in your crew now.";break;}
        if(i.is==Item::Is::Crew){const auto& c=*i.crew;
            if(crews_&&crews_->mine){if(c.id==crews_->mine->id){shelf_=People;card_=0;}else say("You are in a crew already. Leave it first.",now);break;}
            if(c.asked&&c.by.empty()){say("They have not answered yet.",now);break;}
            const bool in=c.open||!c.by.empty();a.crew=crewCall("join",c.id);crewSaid_=in?"You belong to "+c.name+" now.":"You asked. Whoever leads "+c.name+" answers when they are here.";shelf_=Crews;card_=0;break;}
        if(i.is==Item::Is::Side){
            if(standing_&&i.side==standing_->his.side){shelf_=All;card_=0;break;}
            if(standing_&&standing_->his.side>=0&&standing_->changeIn>0){say("You can change sides "+soon(standing_->changeIn)+".",now);break;}
            a.side=factions::Sides[size_t(i.side)].id;leaves_=false;say(std::string("Joining: ")+factions::Sides[size_t(i.side)].name,now,true);break;}
        if(i.is==Item::Is::Mate||i.is==Item::Is::Person){
            const travel::Here* h=i.person;if(i.mate){for(auto& p:here_)if(p.id==i.mate->id)h=&p;if(!h){say(i.mate->name+" is not here right now.",now);break;}}
            if(run.is==Run::Is::Running||run.is==Run::Is::Starting){say("Not while you are in "+run.name+".",now);break;}
            if(const auto no=whyNot(*h);!no.empty()){say(no,now);break;}
            a.visit=h->id;say("On the way to "+h->name+"...",now);shown_=false;break;}
        if(i.is==Item::Is::Home){
            if(run.is==Run::Is::Running||run.is==Run::Is::Starting){say("Not while you are in "+run.name+".",now);break;}
            a.home=i.home->id;say("On the way to "+i.home->name+"...",now);shown_=false;break;}
        if(i.is==Item::Is::Leave){a.line="unload";shown_=false;break;}
        if(i.is==Item::Is::GoBack){a.back=true;shown_=false;break;}
        if(i.is==Item::Is::Event){a=signUp(now);break;}
        if(i.is==Item::Is::Build){a.build=i.job->id;shown_=false;break;}
        if(i.is==Item::Is::Along){a.along=i.room->id;shown_=false;break;}
        if(i.is==Item::Is::Again){goWhenLoaded_=true;join_.reset();a=load(*i.job,last_.second);break;}
        if(i.is==Item::Is::Like){liked_.insert(i.job->id);a.line="like "+i.job->id;say("Thank you: "+i.job->author+" sees it.",now,true);card_=0;break;}
        if(run.is==Run::Is::Running||run.is==Run::Is::Starting){say("You are still in "+run.name+". Leave it first, under Right now.",now);break;}
        if(!i.want&&joins(*i.job)){const int side=i.job->side;shelf_=Porters;card_=0;search_.clear();const auto all=items(run,now);for(size_t n=0;n<all.size();++n)if(all[n].is==Item::Is::Side&&all[n].side==side)card_=n;break;}   // to the card of the side whose work it is
        if(!i.want&&!i.job->locked.empty()){say(whyLocked(*i.job)+" With somebody who has it open you can play it now.",now);break;}
        goWhenLoaded_=i.want!=nullptr;join_.reset();if(i.want&&i.want->team)join_={i.want->team,i.want->began};a=load(*i.job,i.want&&has(i.job->modes,i.want->mode.c_str())?i.want->mode:modeOf(*i.job));break;}}
    return a;}
void Finder::reported(int status,bool again,uint64_t now){
    say(status==200?again?"The owner knows that from you already. Thank you.":"The owner of this server has it now. Thank you.":status==429?"That is enough for this hour. The owner reads what you told already.":
        status==404?"They are not here any more, or this server takes no reports.":"The server did not take it. Try again in a moment.",now,status==200);}
void Finder::type(char32_t c){
    if(about_&&about_->naming){if(unicode::shows(c)&&unicode::characters(typed_)<24&&(c!=32||!typed_.empty())){unicode::append(typed_,c);card_=0;}return;}
    if(about_)return;
    if(!shown_||!unicode::shows(c)||unicode::characters(search_)>=32||(c==32&&search_.empty()))return;
    unicode::append(search_,c);card_=0;}
std::shared_ptr<const overlay::Plan> planOf(const jobs::Job& j){
    struct At { double x,z,r;uint32_t color;bool zone,mark; };std::vector<At> v;std::vector<std::array<double,2>> way;std::vector<std::array<std::array<double,2>,4>> feet;
    auto add=[&](const jobs::Point& p,double r,uint32_t c,bool zone=false,bool mark=false){v.push_back({p.x,p.z,r,c,zone,mark});};
    for(auto& a:j.areas){jobs::Point c=a.at;double r=a.radius;
        if(!a.circle){if(a.corners.empty())continue;c={0,0,0};for(auto& q:a.corners){c.x+=q[0];c.z+=q[1];}c.x/=double(a.corners.size());c.z/=double(a.corners.size());r=0;for(auto& q:a.corners)r=std::max(r,std::hypot(q[0]-c.x,q[1]-c.z));}
        add(c,r,a.capture?Amber:Grey,true);}
    for(auto& o:j.objects){const auto& s=o.spawn;
        if(!o.weather.empty())continue;
        if(const auto* kind=scenerykinds::find(o.structure)){const auto grown=scenerykinds::grown(*kind,o.size);const auto* k=&grown;   // its real foot, turned as it stands; the smallest things are only clutter on a map
            if(std::max(k->w,k->d)<20)continue;
            const double a=o.yaw*3.14159265358979/180,c=std::cos(a),n=std::sin(a),w=k->w*.05,d=k->d*.05;std::array<std::array<double,2>,4> f;size_t i=0;
            for(auto [x,y]:{std::pair{-w,-d},{w,-d},{w,d},{-w,d}})f[i++]={s.at.x+x*c+y*n,s.at.z-x*n+y*c};
            feet.push_back(f);continue;}
        if(!o.structure.empty()){add(s.at,0,0xff8ea0ac);continue;}
        if(!o.vehicle.empty()){add(s.at,0,0xffc4e36f);continue;}
        if(!o.cargo.empty()){add(s.at,0,cargokinds::own(o.cargo)?0xff78a9ff:0xff73dcff);continue;}
        add(s.at,jobs::spawnBoss(s)?0.02:0,Coral);}
    for(auto& t:j.triggers)for(auto& a:t.actions)if(a.kind==jobs::ActionKind::BossTrap||a.kind==jobs::ActionKind::MuleTrap)add(a.at,a.kind==jobs::ActionKind::BossTrap?0.02:0,Coral);
    if(!j.start.anywhere){add(j.start.at,0,Green,false,true);way.push_back({j.start.at.x,j.start.at.z});}
    if(j.line&&j.line->decoded.size()>1){const auto& l=j.line->decoded;const size_t step=std::max<size_t>(1,l.size()/96);for(size_t i=0;i<l.size();i+=step)way.push_back({l[i].x,l[i].z});way.push_back({l.back().x,l.back().z});}
    else for(auto& c:j.checkpoints)way.push_back({c.at.x,c.at.z});
    for(auto& c:j.checkpoints)add(c.at,0,Ice);
    if(j.finish){add(j.finish->at,0,0xffffffff,false,true);way.push_back({j.finish->at.x,j.finish->at.z});}
    else if(j.line&&!j.line->decoded.empty())add(j.line->decoded.back(),0,0xffffffff,false,true);
    if(v.size()<2)return nullptr;
    double x0=1e300,x1=-1e300,z0=1e300,z1=-1e300;auto in=[&](double x,double z,double r){x0=std::min(x0,x-r);x1=std::max(x1,x+r);z0=std::min(z0,z-r);z1=std::max(z1,z+r);};
    for(auto& q:v)in(q.x,q.z,q.zone?q.r:0);
    for(auto& q:way)in(q[0],q[1],0);
    for(auto& f:feet)for(auto& q:f)in(q[0],q[1],0);
    const double wide=std::max({(x1-x0)/.84,(z1-z0)*double(overlay::PlanWide)/.76,40.0}),cx=(x0+x1)/2,cz=(z0+z1)/2;   // metres across the box
    auto out=std::make_shared<overlay::Plan>();auto px=[&](double x){return float(.5+(x-cx)/wide);};auto py=[&](double z){return float(.5-(z-cz)/wide*double(overlay::PlanWide));};
    for(auto& f:feet){std::array<std::array<float,2>,4> b;for(size_t i=0;i<4;++i)b[i]={px(f[i][0]),py(f[i][1])};out->blocks.push_back(b);}
    for(auto& q:v)out->dots.push_back({px(q.x),py(q.z),float(q.zone?q.r/wide:q.r),q.color,q.zone,q.mark});
    if(way.size()>1)for(auto& q:way)out->way.push_back({px(q[0]),py(q[1])});
    out->across=far(wide)+" across";return out;
}
const jobclient::Listed* Finder::next() const {
    if(!last_.first.empty())for(auto& j:jobs_)if(!j.trial&&j.after==last_.first&&j.locked.empty())return &j;
    return nullptr;}
size_t Finder::shelves() const {return crews_?Shelves:Crews;}                    // the last one only where there are crews
void Finder::crews(std::optional<jobclient::Crews> c){
    if(c){std::set<std::string> now;const auto tell=[&](const std::string& what,const std::string& line){now.insert(what);if(!crewTold_.count(what))reached_.push_back(line);};
        for(auto& x:c->invites)tell("i"+std::to_string(x.id),x.by+" asks you into the crew "+x.name+". The answer is in the list");
        for(auto& x:c->asks)tell("a"+std::to_string(x.first),x.second+" wants to join your crew. The answer is in the list");
        crewTold_=std::move(now);}
    crews_=std::move(c);}
void Finder::crewed(int status,const std::string& why,uint64_t now){
    say(status==200?crewSaid_:(status==403||status==429)&&!why.empty()?why:"The server did not take it. Try again in a moment.",now,status==200);}
void Finder::sided(int status,const std::string& why,uint64_t now){
    say(status==200?leaves_?"You play for nobody now.":"What you do from now on counts for them.":status==403&&!why.empty()?why+".":"The server did not take it. Try again in a moment.",now,status==200);}
std::string Finder::peek(const Run& run,uint64_t now){
    if(!shown_)return {};
    const auto v=items(run,now);if(card_>=v.size()||v[card_].is!=Item::Is::Job)return {};
    const std::string& id=v[card_].job->id;if(plans_.count(id))return {};
    if(peeked_!=id){peeked_=id;peekedAt_=now;return {};}
    if(now<peekedAt_+300)return {};                                            // he looks at it, he does not pass over it
    plans_[id]=nullptr;return id;}
size_t Finder::plan(const std::string& id,const std::string& job){
    if(plans_.size()>200)plans_.clear();
    const auto j=jobs::parse(job);auto& m=plans_[id];m=j?planOf(*j):nullptr;return m?m->dots.size():0;}
void Finder::homes(std::vector<places::Listed> v,std::set<std::string> hidden){
    homes_=std::move(v);hidden_=std::move(hidden);const auto rank=[](const places::Listed& p){return p.hub?0:p.mine?1:2;};   // the hub, his own, then the nearest
    std::stable_sort(homes_.begin(),homes_.end(),[&](auto& a,auto& b){const auto x=rank(a),y=rank(b);return x!=y?x<y:(a.away<0?1e9:a.away)<(b.away<0?1e9:b.away);});}
void Finder::week(std::optional<jobclient::Week> w){
#ifndef MUTANT_GOAL_TOLD_AGAIN
    if(w&&week_&&w->goal.met&&!week_->goal.met&&week_->goal.target)
#else
    if(w&&w->goal.met)
#endif
        reached_.push_back(w->goal.me?"This week's goal is reached. 50 points for you.":"This week's goal is reached. Whoever still helps gets 50 points too.");
    week_=std::move(w);}
void Finder::standing(std::optional<jobclient::Standing> s){
    if(s&&s->me&&standing_&&standing_->me){
        const auto was=porterlevel::level(standing_->points),is=porterlevel::level(s->points);
        if(is>was)reached_.push_back(porterlevel::title(is)==std::string(porterlevel::title(was))?"Porter level "+std::to_string(is):"Porter level "+std::to_string(is)+". New title: "+porterlevel::title(is));
        const auto before=porterlevel::medals(standing_->deeds);
        for(auto& m:porterlevel::medals(s->deeds))if(std::none_of(before.begin(),before.end(),[&](auto& b){return b.medal==m.medal&&b.grade>=m.grade;}))reached_.push_back("New medal. "+medalText(m));}
    if(s||!standing_)standing_=std::move(s);}
overlay::Catalogue Finder::catalogue(const Run& run,unsigned region,uint64_t now) const {
    overlay::Catalogue c;c.open=shown_;c.title=about_?about_->name:"Find something to play";c.search=about_&&about_->naming?typed_:search_;c.shelf=shelf_;
    size_t matches=0,deliveries=0,fights=0,all=0;for(auto& j:jobs_){if(j.trial)continue;++all;matches+=j.match;fights+=fight(j);deliveries+=!j.match&&!fight(j);}
    const auto v=items(run,now);
    {auto copy=*this;copy.search_.clear();copy.about_.reset();copy.shelf_=Now;c.shelves={{"Right now",icons::Hands,Green,copy.items(run,now).size()},{"Who is here",icons::People,Mint,here_.size()},{"Matches",icons::Capture,Amber,matches},{"Deliveries and races",icons::Delivery,Ice,deliveries},{"Fights",icons::Skull,Coral,fights},{"Everything",icons::Route,Violet,all},{"Homes",icons::House,Green,homes_.size()},{"Porters",icons::Trophy,Amber,(week_?week_->rows.size()+(week_->goal.target>0):0)+(standing_?standing_->best.size()+standing_->me:0)+(week_&&week_->sided&&standing_&&standing_->me?factions::Count:0)}};if(crews_)c.shelves.push_back({"Crews",icons::Flag,Violet,crews_->rows.size()});}
    for(auto& i:v){
        overlay::Card k;
        if(i.is==Item::Is::Me){const auto& s=*standing_;const auto l=porterlevel::level(s.points);
            k.name=jobclient::levelText(s.points);k.tag="You";k.icon=icons::Trophy;k.tint=Mint;k.text=l>=porterlevel::LevelMost?grouped(s.points)+" points":grouped(porterlevel::from(l+1)-s.points)+" more points to level "+std::to_string(l+1)+".";k.text+=" Your porter level stays for good, whatever save you play. Jobs, matches, deliveries, building, the way you walk and drive, and the likes of others all count.";
            for(auto& m:porterlevel::medals(s.deeds))k.facts+=(k.facts.empty()?"":"|")+medalText(m);
            if(!k.facts.empty())k.about="Medals";k.verb="Find a job";c.cards.push_back(k);continue;}
        if(i.is==Item::Is::Goal){const auto& g=week_->goal;const auto h=(week_->left+1800)/3600;
            k.name="Everyone together";k.tag=g.met?std::string("Reached"):std::to_string(weekgoal::percent(g.points,g.target))+" %";k.icon=icons::People;k.tint=g.met?Mint:Ice;
            k.text=grouped(g.points)+" of "+grouped(g.target)+" points this week, by all of you. ";k.text+=g.met?"It is reached: 50 points for everyone who helped, and for whoever still does.":"When it is reached, everyone who helped gets 50 points.";
            k.facts=count(g.helped,"player","players")+" helped";if(g.me)k.facts+="|You helped";
            k.about="Everything you do counts: jobs, matches, best runs, world events. "+(h>48?std::to_string(h/24)+" days":count(std::max<int64_t>(1,h),"hour","hours"))+" left.";k.verb="Find a job";c.cards.push_back(k);continue;}
        if(i.is==Item::Is::Pick){k.name="Choose a side";k.text="Bridges, MULEs or The Drowned: what you do counts for them, and earns you a rank that others see on your name.";k.icon=icons::Flag;k.tint=Violet;k.verb="Have a look";c.cards.push_back(k);continue;}
        if(i.is==Item::Is::Side){const size_t n=size_t(i.side);const auto& f=factions::Sides[n];const auto& he=standing_->his;const bool his=he.side==i.side;
            k.name=f.name;k.icon=n==0?icons::Delivery:n==1?icons::Mule:icons::Skull;k.tint=n==0?Ice:n==1?Amber:Violet;k.tag=his?"Your side":"";
            k.text=std::string(f.who)+" Their own work: "+f.work;k.facts=grouped(week_->sides[n].first)+" points this week";if(week_->sides[n].second)k.facts+="|"+count(week_->sides[n].second,"player","players");
            {size_t held=0;std::string where;for(size_t l=0;l<lands::Count;++l)if(holds(int(l))==i.side){if(held++<3)where+=(where.empty()?"":", ")+std::string(lands::All[l].name);}
             if(held)k.facts+="|Its land: "+where+(held>3?", "+std::to_string(held-3)+" more":std::string());}
            if(his){const auto up=factions::next(n,he.standing);k.facts=std::string("You: ")+factions::rankName(n,he.standing)+"|"+count(he.standing,"point","points")+"|"+k.facts;k.about=up?grouped(up-he.standing)+" more points to "+factions::rankName(n,up):std::string("The highest rank there is");k.verb="Find a job";k.also={pad_?"X":"Del","leave this side"};}
            else{k.about="A job done: 10 points, a match won: 15, a world event: 40. Their own work counts twice.";k.verb=he.side<0?"Join":standing_->changeIn>0?"Not yet":"Change sides";}
            c.cards.push_back(k);continue;}
        if(i.is==Item::Is::Begin){k.name="Begin a crew";k.text="A crew stays together on this server for good: a name, a mark before each of your names, and what you do counts for all of you. Whoever is here can be asked along.";k.icon=icons::Flag;k.tint=Green;k.verb="Name it";c.cards.push_back(k);continue;}
        if(i.is==Item::Is::Named){const bool typed=&i==&v[0];k.name=i.word.empty()?std::string("Type its name"):i.word;k.text=typed?i.word.empty()?"3 to 24 letters. With a controller, take one of the names beside this.":"This is what others will see.":"A name nobody has to type.";k.icon=icons::Flag;k.tint=typed?Green:Ice;k.verb="Begin with it";c.cards.push_back(k);continue;}
        if(i.is==Item::Is::Asks){k.name=i.asks->second;k.text="Wants to join your crew.";k.tag="Asks";k.icon=icons::Person;k.tint=Amber;k.verb="Take them in";k.also={pad_?"X":"Del","refuse"};c.cards.push_back(k);continue;}
        if(i.is==Item::Is::Mate){const auto& m=*i.mate;k.name=m.name;k.tag=m.here?"Here":m.lead?"Leads it":"";k.icon=icons::Person;k.tint=m.here?Mint:Grey;k.text=m.here?"Is on this server right now.":"Is not here right now.";k.about="Of your crew";if(m.lead)k.facts="Leads it|";k.facts+=count(m.points,"point","points")+" for it this week";
            k.verb=m.here?"Go to them":"Not here";if(crews_->leads)k.also={pad_?"X":"Del","send them away"};c.cards.push_back(k);continue;}
        if(i.is==Item::Is::Crew){const auto& r=*i.crew;const bool his=crews_->mine&&crews_->mine->id==r.id,called=!r.by.empty()&&!crews_->mine;
            k.name=r.name;k.icon=icons::Flag;k.tint=his?Mint:called?Green:Violet;k.tag=his?"Your crew":called?"Asks you":r.asked?"Asked":"";
            k.text=called?r.by+" asks you along.":his?crews_->leads?"You lead it. Under Who is here you ask others along.":"Under Who is here you ask others along.":r.open?"Anybody may join.":"Whoever wants to join has to ask.";
            k.facts="Mark: "+r.mark+"|"+count(r.players,"player","players");if(r.here)k.facts+="|"+std::to_string(r.here)+" here now";k.facts+="|"+count(r.points,"point","points")+" this week";if(his&&crews_->place)k.facts+="|Place "+std::to_string(crews_->place)+" of all crews";
            k.about="A job done: 10 points, a match won: 15, a best run that beats somebody: 25, a world event: 40.";
            k.verb=his?"Who is here":crews_->mine?"Not now":r.asked&&!called?"Asked":called||r.open?"Join":"Ask to join";k.also={pad_?"X":"Del",his?crews_->leads?"open, close or leave it":"leave it":called?"no thanks, or report its name":"report its name"};
            c.cards.push_back(k);continue;}
        if(i.is==Item::Is::Event){const auto& e=*event_;const jobclient::Listed* j=nullptr;for(auto& x:jobs_)if(x.id==e.id)j=&x;
            k.name=e.name;k.tag=when(e.at-now);k.icon=icons::Star;k.tint=Violet;k.text=j&&!j->text.empty()?j->text:e.mode=="race"?"Everyone plays for the side they are on.":"The more of you come, the more there is to fight.";k.about="World event for everyone";
            k.facts=e.signedUp?std::to_string(e.signedUp)+" signed up":"Nobody has signed up yet";if(e.me)k.facts="You are signed up|"+k.facts;
            std::string names;size_t n=0;for(auto& w:e.who)if(!w.second.empty()&&w.first!=self_&&n<6){names+=(n?", ":"")+w.second;++n;}
            if(n)k.facts+="|"+names;k.facts+="|40 points";if(j)if(const auto m=plans_.find(j->id);m!=plans_.end())k.plan=m->second;
            k.verb=e.me?"Do not come":"Sign up";c.cards.push_back(k);continue;}
        if(i.is==Item::Is::Ever){const auto& r=*i.porter;k.name=std::to_string(r.place)+".  "+(r.name.empty()?std::string("A player"):r.name);k.tag="All time";k.icon=r.place<=3?icons::Trophy:icons::Person;k.tint=Violet;
            k.text=jobclient::levelText(r.points);k.facts=count(r.points,"point","points");k.verb="Find a job";c.cards.push_back(k);continue;}
        if(i.is==Item::Is::Porter){const auto& r=*i.porter;constexpr uint32_t Medal[]={0xff5cc8f5,0xffd9d2c8,0xff6fa0d8};const auto h=(week_->left+1800)/3600;
            k.name=std::to_string(r.place)+".  "+(r.name.empty()?std::string("A player"):r.name);k.tag=r.mine?"You":"";k.icon=r.place<=3?icons::Trophy:icons::Person;k.tint=r.place>=1&&r.place<=3?Medal[r.place-1]:Grey;k.text=count(r.points,"point","points");
            for(auto& [n,one,more]:{std::tuple{r.jobs,"job done","jobs done"},{r.wins,"match won","matches won"},{r.best,"best run held","best runs held"}})if(n)k.facts+=(k.facts.empty()?"":"|")+count(n,one,more);
            if(r.made)k.facts+=(k.facts.empty()?"":"|")+std::string("Others played their jobs");
            k.about="This week, "+(h>48?std::to_string(h/24)+" days":count(std::max<int64_t>(1,h),"hour","hours"))+" left. A job done: 10 points, a match won: 15, a best run that beats somebody: 25, others playing a job you made: 2 each.";k.verb="Find a job";c.cards.push_back(k);continue;}
        if(i.is==Item::Is::Choice){const std::string x=i.choice;const bool him=about_->player!=0,still=quiet_.count(about_->player);k.icon=icons::Warn;k.tint=Coral;k.verb="Report";
            if(x=="change"){k.name="Change it";k.text="Fly over it and build on. Save and share has the card that puts it into the world again.";k.icon=icons::Wand;k.tint=Ice;k.verb="Open";}
            else if(x=="down"){k.name="Take it down";k.text="It is gone for everyone. The draft you made it from is still on your PC, if you saved it.";k.icon=icons::Bin;k.verb="Take it down";}
            else if(x=="crew builds"){k.name="My crew may build on it";k.text="Everyone in it can change it and put it back into the world. Nobody but you takes it down, and you can always bring back what you had.";k.icon=icons::People;k.tint=Mint;k.verb="Let them";}
            else if(x=="mine alone"){k.name="Only I change it";k.text="Your crew cannot build on it any more. What they made of it stays.";k.icon=icons::Person;k.tint=Ice;k.verb="Only me";}
            else if(x=="as it was"){std::string who;for(auto& p:homes_)if(p.id==about_->home)who=p.last;k.name="As I left it";k.text=who+" changed it last. This brings back what you put there yourself.";k.icon=icons::Route;k.tint=Amber;k.verb="Bring it back";}
            else if(x=="leave crew"){k.name="Leave this crew";k.text=crews_->mates.size()<2?"You are the last one: it is gone then.":crews_->leads?"Whoever has been in it longest leads it then.":"You can join again, or begin one of your own.";k.icon=icons::Route;k.verb="Leave";}
            else if(x=="crew open"){k.name="Let anybody join";k.text="Whoever wants to come is in your crew at once.";k.icon=icons::People;k.tint=Mint;k.verb="Open it";}
            else if(x=="crew closed"){k.name="Let them ask first";k.text="Whoever wants to come waits for your answer. Those one of you asks along come in at once.";k.icon=icons::People;k.tint=Ice;k.verb="Close it";}
            else if(x=="no thanks"){k.name="No thanks";k.text="The card goes away. They are not told.";k.icon=icons::Route;k.tint=Grey;k.verb="No thanks";}
            else if(x=="send away"){k.name="Send them away";k.text="They are not in your crew any more.";k.icon=icons::Route;k.verb="Send away";}
            else if(x=="ask along"){k.name="Ask them into your crew";k.text="They see a card with the name of your crew, and join with one press.";k.icon=icons::Flag;k.tint=Mint;k.verb="Ask them";}
            else if(x=="crew words"){k.name="Report its name";k.text="Its name does not belong here. The owner of this server looks at it.";}
            else if(x=="leave side"){k.name="Leave this side";k.text="What you did for them stays yours. You can come back, or join another one.";k.icon=icons::Route;k.verb="Leave";}
            else if(x=="hide"){const bool gone=hidden_.count(about_->home);k.name=gone?"Show it again":"Hide it";k.text=gone?"It stands there again, in your game.":"It does not stand in your game any more. Others still see it.";k.icon=icons::Eye;k.tint=gone?Mint:Ice;k.verb=gone?"Show":"Hide";}
            else if(x=="quiet"){k.name=still?"Hear them again":"Silence them";k.text=still?"Their chat, calls, pings and invitations come again.":"No chat, calls, pings or invitations from them, in your game only. They are not told.";k.icon=icons::Person;k.tint=still?Mint:Ice;k.verb=still?"Hear them":"Silence";}
            else if(x=="words"){k.name=him?"Report what they write":"Report its words";k.text=him?"Their name or their chat. The owner of this server gets it with the last lines they wrote.":"Its name or a text in it does not belong here. The owner of this server looks at it.";}
            else if(x=="play"){k.name="Report how they play";k.text="They spoil the game for others on purpose. The owner of this server looks at it.";}
            else if(x=="broken"){k.name="It cannot be finished";k.text="Something in it does not work. The owner of this server looks at it.";k.tint=Amber;}
            else{k.name="Never mind";k.text="Back to the list.";k.icon=icons::Route;k.tint=Grey;k.verb="Back";}
            c.cards.push_back(k);continue;}
        if(i.is==Item::Is::Home){const auto& h=*i.home;const bool gone=hidden_.count(h.id);
            k.name=h.name;k.icon=h.hub?icons::Star:icons::House;k.tint=gone?Grey:h.hub?Violet:h.mine?Mint:Green;k.tag=gone?"Hidden":h.mine&&!h.hub?"Yours":h.away<0?"":h.away<HereMetres?"Near you":far(h.away);
            k.text=h.hub?"Where the people of this server meet.":h.mine?"Your home. It stays here for everyone, also while you are away.":h.by.empty()?std::string("Somebody's home."):"The home of "+h.by+".";if(h.may&&!h.mine&&!h.hub)k.text+=" You may build on it: you are in one crew.";else if(h.mine&&!h.last.empty()&&!h.hub)k.text+=" "+h.last+" changed it last.";else if(h.mine&&h.crew&&!h.hub)k.text+=" Your crew may build on it.";k.text+=" Go back, under Right now, brings you here again.";
            if(!h.hub)k.also={pad_?"X":"Del",h.mine?"change it or take it down":h.may?"change it or hide it":"hide it"};
            k.verb="Go there";c.cards.push_back(k);continue;}
        if(i.is==Item::Is::Person){const auto& h=*i.person;const auto w=wants_.find(h.id);const auto* j=w==wants_.end()||now>=w->second.at+AskMs?nullptr:byDigest(w->second.digest);const bool can=h.why.empty();
            k.name=h.name;k.icon=icons::Person;k.tint=can?Mint:Grey;k.tag=h.metres<0?"":h.metres<100?"Near you":far(h.metres);
            const jobclient::Building* room=nullptr;for(auto& r:rooms_)if(r.by==h.name)room=&r;
            k.text=j?w->second.team?"Is in "+j->name+" right now.":"Wants to play "+j->name+". Join under Right now.":room?"Is building \""+room->name+"\". Build along under Right now.":"Is out in the world.";
            if(standing_)if(const auto p=standing_->here.find(h.id);p!=standing_->here.end())k.facts=jobclient::levelText(p->second);
            if(standing_)if(const auto p=standing_->sides.find(h.id);p!=standing_->sides.end())k.facts+=(k.facts.empty()?"":"|")+std::string(factions::Sides[size_t(p->second.side)].name)+": "+jobclient::rankText(p->second);
            if(standing_)if(const auto p=standing_->marks.find(h.id);p!=standing_->marks.end())k.facts+=(k.facts.empty()?"":"|")+std::string("Crew: ")+p->second;
            if(const auto m=jobclient::medalOf(week_,h.id);!m.empty())k.facts+=(k.facts.empty()?"":"|")+m;
            if(can)k.text+=" You are set down beside them; Go back, under Right now, brings you here again.";else k.text+=" "+whyNot(h);for(auto& [n,t]:{std::pair{h.likes,h.likes>0?grouped(h.likes)+" likes":std::string()},{h.walked,h.walked>=1000?grouped(h.walked/1000)+" km travelled":std::string()},{h.pieces,h.pieces>0?grouped(h.pieces)+" pieces of cargo":std::string()}})if(n>0&&!t.empty())k.facts+=(k.facts.empty()?"":"|")+t;
            const bool still=quiet_.count(h.id);if(still)k.tag="Silenced";k.also={pad_?"X":"Del",crews_&&crews_->mine?"ask into your crew, silence or report":still?"hear or report":"silence or report"};
            if(!k.facts.empty())k.about="As a porter";k.verb=can?"Go to them":"Not right now";c.cards.push_back(k);continue;}
        if(i.is==Item::Is::Leave){k.name="Leave "+run.name;k.text="Give it up. You can start it again later.";k.icon=icons::Route;k.tint=Grey;k.verb="Leave";c.cards.push_back(k);continue;}
        if(i.is==Item::Is::GoBack){k.name="Go back";k.text="Back to where you were before you went to the start.";k.icon=icons::Route;k.tint=Ice;k.verb="Go back";c.cards.push_back(k);continue;}
        if(i.is==Item::Is::Again){k.name="Play again";k.text=i.job->name+": everyone who is still here is asked too.";k.icon=icons::Turn;k.tint=Green;k.verb="Again";c.cards.push_back(k);continue;}
        if(i.is==Item::Is::Build){k.name="Change it";k.text="Open "+i.job->name+" in the Strandbox. Someone else's becomes a copy of your own.";k.icon=icons::Wand;k.tint=Ice;k.verb="Open";c.cards.push_back(k);continue;}
        if(i.is==Item::Is::Along){k.name="Build with "+i.room->by;k.text="\""+i.room->name+"\" is being made right now. Fly over it and build along.";k.tag="Now";k.about=count(int64_t(i.room->building),"player builds","players build")+" it";k.icon=icons::People;k.tint=Green;k.verb="Build along";c.cards.push_back(k);continue;}
        if(i.is==Item::Is::Like){k.name="I liked it";k.text="Tell "+(i.job->author.empty()?std::string("its maker"):i.job->author)+", and put "+i.job->name+" further up for everyone.";k.icon=icons::Star;k.tint=Amber;k.verb="Like";c.cards.push_back(k);continue;}
        const auto& j=*i.job;const bool boss=j.tier=="boss";const std::string mode=i.want&&has(j.modes,i.want->mode.c_str())?i.want->mode:modeOf(j);
        k.name=j.name;k.icon=j.shoot?icons::Rifle:j.match?icons::Capture:boss?icons::Skull:fight(j)?icons::Mule:mode=="race"?icons::Route:icons::Delivery;k.tint=j.match?Amber:fight(j)?Coral:Ice;
        k.tag=i.want&&i.want->team&&!i.wants?std::string("Under way"):i.wants?i.wants==1?i.want->event?std::string("Event"):i.want->name:std::to_string(i.wants)+" players":j.today?"Today":j.match?"Match":"";
        k.text=j.text.empty()?"By "+(j.author.empty()?std::string("a player"):j.author):j.text;
        k.about=i.want&&i.want->team&&!i.wants?count(int64_t(i.want->players),"player is","players are")+" in it, for "+count(int64_t(std::max<uint64_t>(1,(now-std::min(now,i.want->began))/60000)),"minute","minutes"):i.wants?(i.wants==1?i.want->event?std::string("Everyone on the server is invited"):i.want->name+" wants to play this now":std::to_string(i.wants)+" players want to play this now"):j.today?j.todayBest.empty()?std::string("The job of the day. Nobody has done it yet"):"The job of the day. Best so far: "+j.todayBest:"By "+(j.author.empty()?std::string("a player"):j.author);
        std::vector<std::string> f{j.shoot?std::string("Shoot-out"):modeWord(mode),j.teamMin==j.teamMax?count(j.teamMax,"player","players"):std::to_string(j.teamMin)+" to "+std::to_string(j.teamMax)+" players"};
        if(j.lengthM>=100)f.push_back(far(j.lengthM));
        if(boss)f.push_back("Boss");else if(fight(j))f.push_back("Enemies");
        if(j.shoot)f.push_back("Players shoot each other");else if(mode=="hostile")f.push_back("Players may shove you");
        if(j.runs)f.push_back("Played "+count(j.runs,"time","times"));if(j.likes)f.push_back(count(j.likes,"like","likes"));if(!j.best.empty())f.push_back("Best: "+j.best);
        if(j.today){const auto h=(j.todayLeft+1800)/3600;f.push_back(h>1?std::to_string(h)+" h left today":"Its last hour");if(j.todayPlayers)f.push_back(count(j.todayPlayers,"player","players")+" today");}
        if(j.side>=0)f.insert(f.begin(),std::string("For ")+factions::Sides[size_t(j.side)].name);
        const bool locked=!i.want&&!j.locked.empty();const bool side=locked&&joins(j);if(locked){k.tag=side?factions::Sides[size_t(j.side)].name:"Not yet";k.tint=side?j.side==0?Ice:j.side==1?Amber:Violet:Grey;k.about=whyLocked(j);}else if(run.is==Run::Is::Over&&!j.after.empty()&&j.after==last_.first)k.tag="Comes next";
        if(j.place)if(const int l=lands::at(j.region,j.at.x,j.at.z);holds(l)>=0)f.push_back(std::string(lands::All[size_t(l)].name)+", held by "+factions::Sides[size_t(holds(l))].name);
        if(j.trial)f.push_back("Still being built");
        if(j.region&&region&&j.region!=region)f.push_back("On another part of the map");
        for(auto& x:f)k.facts+=(k.facts.empty()?"":"|")+x;
        if(const auto m=plans_.find(j.id);m!=plans_.end())k.plan=m->second;
        if(!j.trial)k.also={pad_?"X":"Del","report"};
        k.verb=i.want?"Join":side?"Join them":locked?"Not yet":"Play";c.cards.push_back(k);}
    c.card=v.empty()?0:std::min(card_,v.size()-1);
    if(c.cards.empty())c.nothing=!search_.empty()?"Nothing here is called that.":shelf_==Crews?std::string("This server keeps no crews."):shelf_==Porters?std::string(week_?"Nobody has points yet this week. Finish a job, win a match or set a best run.":"This server keeps no ranking."):shelf_==Homes?std::string("Nobody has a home here yet. Build one in the Strandbox: Save and share, Let it stay here."):shelf_==People?std::string("Nobody else is here right now. Whoever comes to this server later finds what you build and can beat your runs."):shelf_==Now?"Nobody is looking for players right now. Pick something and others are asked to join you.":jobs_.empty()?build_.empty()?std::string("There is nothing on this server yet."):"There is nothing on this server yet. Close this and press "+build_+" to build the first one.":"Nothing of this kind yet.";
    if(now<sayUntil_){c.nothing=c.say=say_;c.good=good_;}
    return c;}
overlay::Hint Finder::hint(const Run& run,uint64_t now) const {
    auto h=line(run,now);if(h.on&&!h.key.empty()&&h.key==key_&&acts(run,now))h.sub+=(h.sub.empty()?"":h.sub.back()=='.'?" ":". ")+std::string("Hold for the list");return h;}
overlay::Hint Finder::line(const Run& run,uint64_t now) const {
    using Is=Run::Is;overlay::Hint h;if(shown_)return h;h.key=key_;
    if(now<sayUntil_){h.on=true;h.text=say_;h.key.clear();h.color=Amber;return h;}
    switch(run.is){
    case Is::Loaded:h.on=true;h.color=Ice;
        if(run.metres<=GoMetres){h.key.clear();h.text="Walk to the start: "+far(run.metres);}
        else if(!run.reachable){h.key.clear();h.text=run.name+" is on another part of the map";}
        else{h.text="Go to the start of "+run.name;h.sub=far(run.metres)+" away";}
        if(run.coming)h.sub+=(h.sub.empty()?"":", ")+std::to_string(run.coming)+" more on the way";return h;
    case Is::Ready:h.on=true;h.color=Green;
        if(const auto* w=underWay(run,now)){h.text=run.name+" is under way";h.sub="Join: "+count(int64_t(w->players),"player is","players are")+" in it";return h;}
        h.text="Start "+run.name;h.sub=run.here?std::to_string(run.here+1)+" players here":"Only you are here";
        if(run.coming)h.sub+=", "+std::to_string(run.coming)+" on the way";
        if(run.here+1<run.min){h.text="Waiting for players";h.sub=std::to_string(run.here+1)+" of "+std::to_string(run.min)+" here"+(run.coming?", "+std::to_string(run.coming)+" on the way":std::string());h.key.clear();}
        return h;
    case Is::Starting:case Is::Running:return h;
    default:break;}
    const bool asks=came_!=Came::Deliver;   // whoever came to deliver in peace finds the others' wishes under Right now
    if(const auto [w,j]=newest(now);w&&asks){h.on=true;h.ask=true;h.color=Green;h.text=w->event?j->name+" starts now":j->trial?w->name+" is building "+j->name+" and wants to try it":w->name+" wants to play "+j->name;h.sub=std::string(j->shoot?"A shoot-out: players shoot each other. ":"")+"Join: you are taken to the start";return h;}
    if(run.is==Is::Over&&overAt_&&now<overAt_+AfterMs&&!last_.first.empty()){h.on=true;h.color=Ice;h.text="What next?";if(const auto* n=next()){h.text="Next: "+n->name;h.sub="The story goes on";return h;}h.sub=liked_.count(last_.first)?"Again, or something else":"Again, like it, or something else";return h;}
    if(event_&&eventNear(now)&&(event_->me||asks)&&run.is!=Is::Running){h.on=true;h.color=Violet;h.text=event_->name+": "+when(event_->at-now);
        if(event_->me){h.key.clear();h.sub="You are signed up and will be taken there";}else{h.ask=true;h.sub="World event for everyone. Press to sign up";}return h;}
    if(now<landUntil_&&told_==land_&&holds(land_)>=0){h.on=true;h.key.clear();h.color=Grey;h.text=lands::All[size_t(land_)].name;h.sub=std::string("Held by ")+factions::Sides[size_t(holds(land_))].name;return h;}
    const bool builds=!build_.empty(),second=now>=firstAt_+HelloMs;   // whoever came to build is told of that key first
    if(!firstAt_||now>=firstAt_+(builds?2:1)*HelloMs)return h;
    if(second==(builds&&came_==Came::Build)){
        h.on=true;h.color=Ice;h.text=came_==Came::Deliver?"Find a delivery":came_==Came::People?"See who is here":"Find something to play";const jobclient::Listed* day=nullptr;for(auto& j:jobs_)if(j.today)day=&j;h.sub=!here_.empty()?here_.size()==1?here_[0].name+" is here too":count(int64_t(here_.size()),"other is","others are")+" here":day?"Today: "+day->name:jobs_.empty()?std::string():count(int64_t(jobs_.size()),"job","jobs")+" on this server";}
    else{h.on=true;h.color=Ice;h.key=build_;h.text="Build your own job";h.sub="Fly over the world and place anything";}
    return h;}
}
