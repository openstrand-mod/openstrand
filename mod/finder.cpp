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
enum Shelf : size_t { Now=0,People,Matches,Deliveries,Fights,All,Porters,Shelves };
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
std::string modeWord(const std::string& m){return m=="hostile"?"Hostile match":m=="race"?"Against each other":"Together";}
}
void Finder::jobs(std::vector<jobclient::Listed> v){
    std::stable_sort(v.begin(),v.end(),[](const jobclient::Listed& a,const jobclient::Listed& b){return a.today!=b.today?a.today:liked(a)!=liked(b)?liked(a)>liked(b):a.published>b.published;});
    jobs_=std::move(v);
    if(link_.empty())return;
    size_t i=0;for(auto& j:jobs_){if(j.id==link_){shown_=true;shelf_=All;card_=i;search_.clear();link_.clear();return;}++i;}
    say_="The job of that link is not on this server any more.";sayUntil_=UINT64_MAX;link_.clear();
}
void Finder::show(const std::string& id){link_=id;}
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
        if(about_->player)for(auto c:him)add(c);else for(auto c:job)add(c);
        return v;}
    if(q.empty()&&shelf_==Now){
        std::map<const jobclient::Listed*,Item> by;std::vector<const jobclient::Listed*> order;
        for(auto& [id,w]:wants_)if(now<w.at+AskMs)if(auto* j=byDigest(w.digest)){auto& i=by[j];if(!i.job)order.push_back(j);i.job=j;if(!i.want||(i.want->team&&!w.team)||(bool(i.want->team)==bool(w.team)&&w.at>i.want->at))i.want=&w;i.wants+=w.team?0:1;}   // who only wants to begin comes before a run under way
        for(auto* j:order)v.push_back(by[j]);
        const jobclient::Listed* last=nullptr;for(auto& j:jobs_)if(j.id==last_.first)last=&j;
        const bool over=run.is==Run::Is::Over&&last,open=run.is!=Run::Is::Starting&&run.is!=Run::Is::Running;
        if(over){v.push_back({Item::Is::Again,last,nullptr,0,nullptr});if(!last->trial&&!liked_.count(last->id))v.push_back({Item::Is::Like,last,nullptr,0,nullptr});}   // what the key said comes next
        if(open&&!build_.empty())for(auto& r:rooms_)v.push_back({Item::Is::Along,nullptr,nullptr,0,&r});   // somebody who waits for others, before what is there all day
        if(open)for(auto& j:jobs_)if(j.today&&!by.count(&j)&&!(over&&&j==last)){Item i;i.job=&j;v.push_back(i);}   // always something to do
        if(open&&last&&!last->trial&&!build_.empty())v.push_back({Item::Is::Build,last,nullptr,0,nullptr});
        if(run.is!=Run::Is::None&&run.is!=Run::Is::Over)v.push_back({Item::Is::Leave,nullptr,nullptr,0,nullptr});
        if(canGoBack_&&run.is!=Run::Is::Running&&run.is!=Run::Is::Starting)v.push_back({Item::Is::GoBack,nullptr,nullptr,0,nullptr});
        return v;}
    if(q.empty()&&shelf_==People){for(auto& h:here_){Item i;i.is=Item::Is::Person;i.person=&h;v.push_back(i);}return v;}
    if(q.empty()&&shelf_==Porters){if(week_)for(auto& p:week_->rows){Item i;i.is=Item::Is::Porter;i.porter=&p;v.push_back(i);}return v;}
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
    if(run.is!=Is::Running)if(const auto [w,j]=newest(now);w){goWhenLoaded_=true;join_.reset();return load(*j,w->mode.empty()?modeOf(*j):w->mode);}
    open(now);a.refresh=true;{const auto v=items(run,now);if(std::all_of(v.begin(),v.end(),[](const Item& i){return i.is==Item::Is::Job&&!i.want;}))shelf_=All;}   // nobody asks: everything, the job of the day first
    return a;}
Act Finder::key(Key k,const Run& run,uint64_t now){
    Act a;if(!shown_)return a;
    constexpr size_t Columns=4;auto v=items(run,now);const size_t n=v.size();if(card_>=n)card_=n?n-1:0;
    if(about_&&(k==Key::Back||k==Key::Erase)){card_=about_->card;about_.reset();return a;}
    if(about_&&(k==Key::PageUp||k==Key::PageDown||(k==Key::Left&&!card_)||(k==Key::Right&&card_+1>=n)))return a;   // one step back first
    switch(k){
    case Key::Back:if(!search_.empty()){search_.clear();card_=0;}else shown_=false;break;
    case Key::Erase:if(!search_.empty()){search_=unicode::cut(search_,search_.size()-1);card_=0;}break;   // a whole last character
    case Key::More:
        if(!about_&&n&&v[card_].is==Item::Is::Person)about_=About{v[card_].person->id,"",v[card_].person->name,card_};
        else if(!about_&&n&&v[card_].is==Item::Is::Job&&!v[card_].job->trial)about_=About{0,v[card_].job->id,v[card_].job->name,card_};
        else break;
        card_=0;break;
    case Key::PageUp:search_.clear();shelf_=(shelf_+Shelves-1)%Shelves;card_=0;break;
    case Key::PageDown:search_.clear();shelf_=(shelf_+1)%Shelves;card_=0;break;
    case Key::Left:if(n&&card_%Columns)--card_;else{search_.clear();shelf_=(shelf_+Shelves-1)%Shelves;card_=0;}break;
    case Key::Right:if(n&&card_%Columns<Columns-1&&card_+1<n)++card_;else{search_.clear();shelf_=(shelf_+1)%Shelves;card_=0;}break;
    case Key::Up:if(card_>=Columns)card_-=Columns;break;
    case Key::Down:if(card_+Columns<n)card_+=Columns;else if(n&&card_/Columns<(n-1)/Columns)card_=n-1;break;
    case Key::Enter:{
        if(!n)break;const auto& i=v[card_];
        if(i.is==Item::Is::Choice){
            const About it=*about_;const std::string c=i.choice;about_.reset();card_=it.card;
            if(c=="quiet"){a.quiet=it.player;a.name=it.name;say(quiet_.count(it.player)?"You hear "+it.name+" again.":it.name+" is silent for you now.",now,true);}
            else if(c!="back"){a.report=it.player?"{\"player\":\""+std::to_string(it.player)+"\",\"why\":\""+c+"\"}":"{\"job\":\""+it.job+"\",\"why\":\""+c+"\"}";say("Telling the owner of this server...",now,true);}   // a server's job id: letters and digits
            break;}
        if(i.is==Item::Is::Porter){shelf_=All;card_=0;break;}
        if(i.is==Item::Is::Person){
            if(run.is==Run::Is::Running||run.is==Run::Is::Starting){say("Not while you are in "+run.name+".",now);break;}
            if(const auto no=whyNot(*i.person);!no.empty()){say(no,now);break;}
            a.visit=i.person->id;say("On the way to "+i.person->name+"...",now);shown_=false;break;}
        if(i.is==Item::Is::Leave){a.line="unload";shown_=false;break;}
        if(i.is==Item::Is::GoBack){a.back=true;shown_=false;break;}
        if(i.is==Item::Is::Build){a.build=i.job->id;shown_=false;break;}
        if(i.is==Item::Is::Along){a.along=i.room->id;shown_=false;break;}
        if(i.is==Item::Is::Again){goWhenLoaded_=true;join_.reset();a=load(*i.job,last_.second);break;}
        if(i.is==Item::Is::Like){liked_.insert(i.job->id);a.line="like "+i.job->id;say("Thank you: "+i.job->author+" sees it.",now,true);card_=0;break;}
        if(run.is==Run::Is::Running||run.is==Run::Is::Starting){say("You are still in "+run.name+". Leave it first, under Right now.",now);break;}
        goWhenLoaded_=i.want!=nullptr;join_.reset();if(i.want&&i.want->team)join_={i.want->team,i.want->began};a=load(*i.job,i.want&&has(i.job->modes,i.want->mode.c_str())?i.want->mode:modeOf(*i.job));break;}}
    return a;}
void Finder::reported(int status,bool again,uint64_t now){
    say(status==200?again?"The owner knows that from you already. Thank you.":"The owner of this server has it now. Thank you.":status==429?"That is enough for this hour. The owner reads what you told already.":
        status==404?"They are not here any more, or this server takes no reports.":"The server did not take it. Try again in a moment.",now,status==200);}
void Finder::type(char32_t c){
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
overlay::Catalogue Finder::catalogue(const Run& run,unsigned region,uint64_t now) const {
    overlay::Catalogue c;c.open=shown_;c.title=about_?about_->name:"Find something to play";c.search=search_;c.shelf=shelf_;
    size_t matches=0,deliveries=0,fights=0,all=0;for(auto& j:jobs_){if(j.trial)continue;++all;matches+=j.match;fights+=fight(j);deliveries+=!j.match&&!fight(j);}
    const auto v=items(run,now);
    {auto copy=*this;copy.search_.clear();copy.about_.reset();copy.shelf_=Now;c.shelves={{"Right now",icons::Hands,Green,copy.items(run,now).size()},{"Who is here",icons::People,Mint,here_.size()},{"Matches",icons::Capture,Amber,matches},{"Deliveries and races",icons::Delivery,Ice,deliveries},{"Fights",icons::Skull,Coral,fights},{"Everything",icons::Route,Violet,all},{"Porters of the week",icons::Trophy,Amber,week_?week_->rows.size():0}};}
    for(auto& i:v){
        overlay::Card k;
        if(i.is==Item::Is::Porter){const auto& r=*i.porter;constexpr uint32_t Medal[]={0xff5cc8f5,0xffd9d2c8,0xff6fa0d8};const auto h=(week_->left+1800)/3600;
            k.name=std::to_string(r.place)+".  "+(r.name.empty()?std::string("A player"):r.name);k.tag=r.mine?"You":"";k.icon=r.place<=3?icons::Trophy:icons::Person;k.tint=r.place>=1&&r.place<=3?Medal[r.place-1]:Grey;k.text=count(r.points,"point","points");
            for(auto& [n,one,more]:{std::tuple{r.jobs,"job done","jobs done"},{r.wins,"match won","matches won"},{r.best,"best run held","best runs held"}})if(n)k.facts+=(k.facts.empty()?"":"|")+count(n,one,more);
            if(r.made)k.facts+=(k.facts.empty()?"":"|")+std::string("Others played their jobs");
            k.about="This week, "+(h>48?std::to_string(h/24)+" days":count(std::max<int64_t>(1,h),"hour","hours"))+" left. A job done: 10 points, a match won: 15, a best run that beats somebody: 25, others playing a job you made: 2 each.";k.verb="Find a job";c.cards.push_back(k);continue;}
        if(i.is==Item::Is::Choice){const std::string x=i.choice;const bool him=about_->player!=0,still=quiet_.count(about_->player);k.icon=icons::Warn;k.tint=Coral;k.verb="Report";
            if(x=="quiet"){k.name=still?"Hear them again":"Silence them";k.text=still?"Their chat, calls, pings and invitations come again.":"No chat, calls, pings or invitations from them, in your game only. They are not told.";k.icon=icons::Person;k.tint=still?Mint:Ice;k.verb=still?"Hear them":"Silence";}
            else if(x=="words"){k.name=him?"Report what they write":"Report its words";k.text=him?"Their name or their chat. The owner of this server gets it with the last lines they wrote.":"Its name or a text in it does not belong here. The owner of this server looks at it.";}
            else if(x=="play"){k.name="Report how they play";k.text="They spoil the game for others on purpose. The owner of this server looks at it.";}
            else if(x=="broken"){k.name="It cannot be finished";k.text="Something in it does not work. The owner of this server looks at it.";k.tint=Amber;}
            else{k.name="Never mind";k.text="Back to the list.";k.icon=icons::Route;k.tint=Grey;k.verb="Back";}
            c.cards.push_back(k);continue;}
        if(i.is==Item::Is::Person){const auto& h=*i.person;const auto w=wants_.find(h.id);const auto* j=w==wants_.end()||now>=w->second.at+AskMs?nullptr:byDigest(w->second.digest);const bool can=h.why.empty();
            k.name=h.name;k.icon=icons::Person;k.tint=can?Mint:Grey;k.tag=h.metres<0?"":h.metres<100?"Near you":far(h.metres);
            const jobclient::Building* room=nullptr;for(auto& r:rooms_)if(r.by==h.name)room=&r;
            k.text=j?w->second.team?"Is in "+j->name+" right now.":"Wants to play "+j->name+". Join under Right now.":room?"Is building \""+room->name+"\". Build along under Right now.":"Is out in the world.";
            if(const auto m=jobclient::medalOf(week_,h.id);!m.empty())k.facts=m;
            if(can)k.text+=" You are set down beside them; Go back, under Right now, brings you here again.";else k.text+=" "+whyNot(h);for(auto& [n,t]:{std::pair{h.likes,h.likes>0?grouped(h.likes)+" likes":std::string()},{h.walked,h.walked>=1000?grouped(h.walked/1000)+" km travelled":std::string()},{h.pieces,h.pieces>0?grouped(h.pieces)+" pieces of cargo":std::string()}})if(n>0&&!t.empty())k.facts+=(k.facts.empty()?"":"|")+t;
            const bool still=quiet_.count(h.id);if(still)k.tag="Silenced";k.also={pad_?"X":"Del",still?"hear or report":"silence or report"};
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
        if(j.trial)f.push_back("Still being built");
        if(j.region&&region&&j.region!=region)f.push_back("On another part of the map");
        for(auto& x:f)k.facts+=(k.facts.empty()?"":"|")+x;
        if(const auto m=plans_.find(j.id);m!=plans_.end())k.plan=m->second;
        if(!j.trial)k.also={pad_?"X":"Del","report"};
        k.verb=i.want?"Join":"Play";c.cards.push_back(k);}
    c.card=v.empty()?0:std::min(card_,v.size()-1);
    if(c.cards.empty())c.nothing=!search_.empty()?"Nothing here is called that.":shelf_==Porters?std::string(week_?"Nobody has points yet this week. Finish a job, win a match or set a best run.":"This server keeps no ranking."):shelf_==People?std::string("Nobody else is here right now. Whoever comes to this server later finds what you build and can beat your runs."):shelf_==Now?"Nobody is looking for players right now. Pick something and others are asked to join you.":jobs_.empty()?build_.empty()?std::string("There is nothing on this server yet."):"There is nothing on this server yet. Close this and press "+build_+" to build the first one.":"Nothing of this kind yet.";
    if(now<sayUntil_){c.nothing=c.say=say_;c.good=good_;}
    return c;}
overlay::Hint Finder::hint(const Run& run,uint64_t now) const {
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
    if(const auto [w,j]=newest(now);w){h.on=true;h.ask=true;h.color=Green;h.text=w->event?j->name+" starts now":j->trial?w->name+" is building "+j->name+" and wants to try it":w->name+" wants to play "+j->name;h.sub=std::string(j->shoot?"A shoot-out: players shoot each other. ":"")+"Join: you are taken to the start";return h;}
    if(run.is==Is::Over&&overAt_&&now<overAt_+AfterMs&&!last_.first.empty()){h.on=true;h.color=Ice;h.text="What next?";h.sub=liked_.count(last_.first)?"Again, or something else":"Again, like it, or something else";return h;}
    if(firstAt_&&now<firstAt_+HelloMs){h.on=true;h.color=Ice;h.text="Find something to play";const jobclient::Listed* day=nullptr;for(auto& j:jobs_)if(j.today)day=&j;h.sub=!here_.empty()?here_.size()==1?here_[0].name+" is here too":count(int64_t(here_.size()),"other is","others are")+" here":day?"Today: "+day->name:jobs_.empty()?std::string():count(int64_t(jobs_.size()),"job","jobs")+" on this server";}
    else if(firstAt_&&!build_.empty()&&now<firstAt_+2*HelloMs){h.on=true;h.color=Ice;h.key=build_;h.text="Build your own job";h.sub="Fly over the world and place anything";}
    return h;}
}
