#include "groupmenu.h"
#include "icons.h"
#include "../world/json.h"
#include <algorithm>
#include <cmath>
namespace mod::groupmenu {
using json::Value;
namespace {
constexpr uint32_t rgb(uint32_t c){return 0xff000000|(c&0xff)<<16|(c&0xff00)|(c>>16&0xff);}   // 0xAABBGGRR
constexpr uint32_t Sky=rgb(0x8BE0FF),Gold=rgb(0xFFCF5C),Good=rgb(0x8CE99A),Bad=rgb(0xFF7A78),Violet=rgb(0xC09BF4),Grey=rgb(0xA9BAC6);
struct Look { uint16_t icon;uint32_t tint; };
std::string num(int64_t n){return std::to_string(n);}
std::string times(const std::string& what,int64_t n){return n>1?what+" \xC3\x97"+num(n):what;}
void part(std::string& to,const std::string& t){if(!t.empty())to+=(to.empty()?"":"|")+t;}
std::string ago(int64_t s){
    if(s<60)return "just now";
    if(s<3600)return num(s/60)+" min ago";
    if(s<86400)return num(s/3600)+" h ago";
    return s<2*86400?"1 day ago":num(s/86400)+" days ago";}
std::string kilos(double w){char b[32];std::snprintf(b,sizeof b,w<10&&std::fabs(w-std::round(w))>.05?"%.1f kg":"%.0f kg",w);return b;}
std::string metres(double m){char b[32];if(m<1000)std::snprintf(b,sizeof b,"%.0f m",m);else std::snprintf(b,sizeof b,"%.1f km",m/1000);return b;}
Look lookOf(const std::string& kind){
    if(kind=="taken")return {icons::Hands,Gold};
    if(kind=="delivered")return {icons::Delivery,Good};
    if(kind=="given")return {icons::Hands,Good};
    if(kind=="stolen")return {icons::Mule,Bad};
    if(kind=="dropped")return {icons::Pin,Gold};
    if(kind=="lost")return {icons::Warn,Bad};
    if(kind=="gone")return {icons::Bin,Grey};
    if(kind=="gear")return {icons::Exo,Sky};
    if(kind=="fetched"||kind=="aside")return {icons::Crate,Sky};
    if(kind=="split")return {icons::Route,Gold};
    if(kind=="moved")return {icons::Undo,Gold};
    return {icons::Flag,Violet};}
int partOf(const Line& l){return l.kind=="story"||l.kind=="split"||l.kind=="moved"?0:l.kind=="gear"||l.kind=="fetched"||l.kind=="aside"?2:1;}
// What happened, in one line; who did it stands first where somebody did.
std::string sentence(const Line& l){
    const std::string by=l.by.empty()?"Somebody":l.by,his=l.whom;const auto& k=l.kind;
    if(k=="taken")return l.mine?his.empty()?"You picked up cargo":"You picked up "+his+"'s cargo":by+" picked up your cargo";
    if(k=="delivered")return l.mine?his.empty()?"You delivered cargo":"You delivered "+his+"'s cargo":by+" delivered your cargo";
    if(k=="given")return l.mine?his.empty()?"You gave cargo away":"You gave "+his+" cargo":by+" gave you cargo";
    if(k=="stolen")return "A MULE took your cargo";
    if(k=="dropped")return "Your cargo was put down";
    if(k=="lost")return l.mine?"You lost cargo":l.by.empty()?"Your cargo was lost":by+" lost your cargo";
    if(k=="gone")return l.mine?"Your cargo is used up":l.by.empty()?"Your cargo is gone":by+" used up your cargo";
    if(k=="gear")return "Your own things are with you again";
    if(k=="fetched")return "You fetched what waited for you";
    if(k=="aside")return "You put cargo back";
    if(k=="story")return l.mine?"You took the story further":by+" took the story further";
    if(k=="split")return l.mine?"You played the story another way":by+" played the story another way";
    if(k=="moved")return l.mine?"You chose where the group's story goes on":by+" chose where the group's story goes on";
    return "Something happened to your cargo";}
std::string about(const Line& l){
    const auto& k=l.kind;
    if(k=="taken")return l.mine?"":"They can hand it in, or give it back to you.";
    if(k=="delivered")return l.mine?"":l.order?"If you still have this order, your own copy lies at its destination.":"It has arrived.";
    if(k=="stolen")return "MULEs bring what they take to their camp. You can get it back there.";
    if(k=="dropped")return "You were away for a long time, so it lies where you were last.";
    if(k=="lost")return "Nobody has it now. Whoever finds it can pick it up.";
    if(k=="gone")return "It was used, recycled or broken.";
    if(k=="gear")return "After you went on from the group's save, you got your own things back.";
    if(k=="fetched"||k=="aside")return "";
    if(k=="story")return "The group's save has these orders finished now.";
    if(k=="split")return "There are two versions of the group's story now. The owner of the server chooses which one goes on.";
    if(k=="moved")return "The group goes on from the save that was chosen.";
    return "";}
const char* when(int64_t s){return s<3600?"In the last hour":s<86400?"In the last day":s<7*86400?"In the last week":"Before that";}
Value parsed(const std::string& s){try{return json::parse(s);}catch(const std::exception&){return {};}}
}
std::optional<Journal> journalOf(const std::string& body,int64_t seconds){
    const Value d=parsed(body);if(!d.isObject()||d.get("format").integer(0)!=1||!d.get("version").isString())return {};
    Journal j;j.version=d.get("version").string();if(d.get("unchanged").boolean()){j.unchanged=true;return j;}
    if(!d.get("lines").isArray())return {};
    j.seen=uint64_t(std::max<int64_t>(0,d.get("seen").integer(0)));
    for(auto& e:d.get("lines").items()){Line l;l.id=uint64_t(std::max<int64_t>(0,e.get("id").integer(0)));if(!l.id)continue;
        l.at=seconds-e.get("ago").integer(0);l.kind=e.get("kind").string();l.by=e.get("by").string();l.whom=e.get("whom").string();l.mine=e.get("mine").boolean();l.everybody=e.get("everybody").boolean();l.undone=e.get("undone").boolean();
        l.hash=uint32_t(e.get("hash").integer(0));l.count=std::max<int64_t>(1,e.get("count").integer(1));l.order=e.get("order").integer(0);l.kept=e.get("kept").integer(0);l.made=e.get("made").integer(0);l.waiting=e.get("waiting").integer(0);l.undo=e.get("undo").integer(0);
        for(auto& o:e.get("orders").items())l.orders.push_back(o.integer(0));
        j.lines.push_back(std::move(l));}
    for(auto& e:d.get("waiting").items()){Batch b;b.id=e.get("batch").string();if(b.id.empty())continue;
        b.how=e.get("how").string();b.at=seconds-e.get("ago").integer(0);b.ready=e.get("ready").boolean();
        for(auto& i:e.get("items").items()){Item x;x.n=i.get("n").integer(0);x.hash=uint32_t(i.get("hash").integer(0));x.amount=i.get("amount").real();x.where=i.get("where").string();x.carrier=i.get("carrier").string();x.slot=int(i.get("slot").integer(0));if(x.n>0)b.items.push_back(std::move(x));}
        if(!b.items.empty())j.waiting.push_back(std::move(b));}
    for(auto& i:d.get("fetched").items())j.fetched.insert(i.string());
    for(auto& e:d.get("elsewhere").items()){Far f;f.id=e.get("id").string();f.hash=uint32_t(e.get("hash").integer(0));if(f.id.empty()||!f.hash)continue;
        f.where=e.get("where").string();f.who=e.get("who").string();f.amount=e.get("amount").real();f.order=e.get("order").integer(0);f.unit=int(e.get("unit").integer(-1));f.area=e.get("area").integer(0);
        if(e.has("x")){f.placed=true;f.at={e.get("x").real(),e.get("y").real(),e.get("z").real()};}
        j.elsewhere.push_back(std::move(f));}
    return j;}
std::optional<Story> storyOf(const std::string& document){
    const Value d=parsed(document);if(!d.isObject()||d.get("format").integer(0)!=1||!d.get("orders").isArray())return {};
    const auto text=[](const Value& v){return v.isString()?v.string():std::string();};
    Story s;const int64_t me=d.get("me").integer(0);
    for(auto& e:d.get("orders").items()){Story::Order o;o.mission=e.get("mission").integer(0);if(o.mission<=0)continue;
        o.number=e.get("number").isInt()?e.get("number").integer():-1;o.name=text(e.get("name"));o.here=e.get("here").boolean();
        const auto& u=e.get("units");std::set<int64_t> in;for(const char* k:{"delivered_here","delivered_group"})for(auto& n:u.get(k).items())in.insert(n.integer(0));
        o.total=u.get("total").isInt()?int(u.get("total").integer()):-1;o.delivered=int(in.size());o.missing=int(u.get("missing").items().size());o.pickUp=int(u.get("pick_up").items().size());o.byItself=e.get("by_itself").boolean();
        for(auto& p:e.get("participants").items())o.who.push_back({text(p.get("name")),p.get("you").boolean(),text(p.get("status"))=="ready"});
        for(auto& c:e.get("cases").items()){const auto where=text(c.get("where"));
            if(where=="delivered"||where=="gone")continue;
            if(c.get("mine").boolean())++o.mine;
            else if(where=="ground")++o.lying;
            else if(where=="mule"||where=="post")++o.mules;
            else{const auto who=text(c.get("holder_name"));auto w=std::find_if(o.with.begin(),o.with.end(),[&](auto& x){return x.first==who;});if(w==o.with.end())o.with.push_back({who,1});else ++w->second;}}
        s.orders.push_back(std::move(o));}
    std::stable_sort(s.orders.begin(),s.orders.end(),[](const Story::Order& a,const Story::Order& b){return world::groupstory::number(a.mission)&&!world::groupstory::number(b.mission);});   // the main orders first
    // What keeps an order from ending for everybody: the first thing said of it that he can do something about, or that explains it.
    for(auto& b:d.get("blockers").items())for(auto& o:s.orders)if(o.mission==b.get("mission").integer(0)&&o.why.empty()){const auto c=text(b.get("code"));if(c=="multiple_destinations"||c=="not_shared"||c=="waiting_for_players")o.why=c=="not_shared"?c+":"+text(b.get("detail").get("reason")):c;}
    for(auto& e:d.get("decisions").items())if(text(e.get("type"))=="early_finish"){Story::Ask a;a.mission=e.get("mission").integer(0);a.party=e.get("asker").integer(0);a.nonce=e.get("nonce").integer(0);a.by=text(e.get("asker_name"));a.mine=text(e.get("mine"));
        a.missing=int64_t(e.get("missing_units").items().size());a.agreed=e.get("agreed").integer(0);a.of=e.get("of").integer(0);a.left=e.get("deadline_s").integer(0);if(a.mission>0&&(a.party||me==0))s.asks.push_back(std::move(a));}
    return s;}
void put(std::optional<overlay::Vec3>& at,double& metres,const std::array<double,3>& there,const std::array<double,3>& me){at=overlay::Vec3{there[0],there[2],there[1]};metres=std::hypot(there[0]-me[0],there[2]-me[2]);}
std::optional<Wish> standing(const Turn& t,std::optional<Wish> w){
    if(!w||w->of!=t.of)return {};
    if(w->say=="undo")return t.back&&t.back->of==w->back?w:std::nullopt;
    return t.kind.empty()||world::groupstory::about(*w,t.of,t.epoch,t.generation)?w:std::nullopt;}   // no word from the server yet: it stands until there is one
std::vector<Thing> thingsOf(std::vector<Thing> out,const std::vector<Far>& far,const std::set<int64_t>& underWay,int64_t area,const std::array<double,3>& me){
    std::set<std::string> with;for(auto& t:out)if(!t.id.empty())with.insert(t.id);
    for(auto& f:far){
        if(with.count(f.id))continue;                                                     // he has it by now; the server's list is a little older
#ifndef MUTANT_GROUPMENU_ANY_ORDER
        if(f.unit>=0&&!underWay.count(f.order))continue;                                  // an order that is not his now
#endif
        Thing t;t.id=f.id;t.hash=f.hash;t.amount=f.amount;t.order=f.order;t.who=f.who;const bool mule=f.where=="mule"||f.where=="post";
        t.is=mule?Thing::Is::Mule:!f.who.empty()?Thing::Is::Other:Thing::Is::Ground;
        // The way is only shown where he is: another part of the map has places of its own.
        if(f.placed&&(!f.area||!area||f.area==area))put(t,f.at,me);
        out.push_back(std::move(t));}
    std::stable_sort(out.begin(),out.end(),[](const Thing& a,const Thing& b){const auto far=[](const Thing& t){return std::pair<int,double>(int(t.is),t.metres<0?1e18:t.metres);};return far(a)<far(b);});   // the near ones first
    return out;}
std::string codeOf(const std::string& body){
    const auto t=parsed(body).get("message").string();const auto at=t.rfind(" (");
    return at==std::string::npos||t.back()!=')'?std::string():t.substr(at+2,t.size()-at-3);}
std::vector<std::string> bodies(const Act& a){
    std::vector<std::string> out;auto v=Value::object();using Is=Act::Is;
    if(a.is==Is::Fetch)for(auto& [batch,items]:a.batches){v=Value::object();v.set("op","restore");v.set("batch",batch);if(!items.empty()){auto l=Value::array();for(auto n:items)l.push(n);v.set("items",l);}out.push_back(v.dump());}
    else if(a.is==Is::Aside){v.set("op","aside");auto l=Value::array();for(auto& i:a.ids)l.push(i);v.set("ids",l);out.push_back(v.dump());}
    else if(a.is==Is::Undo||a.is==Is::Seen){v.set("op",a.is==Is::Undo?"undo":"seen");v.set("id",a.line);out.push_back(v.dump());}
    return out;}
std::string Menu::item(uint32_t hash,double amount) const {auto t=names_.item?names_.item(hash,amount):std::string();return t.empty()?"Cargo":t;}
std::string Menu::order(int64_t m) const {return names_.order&&m?names_.order(m):std::string();}
void Menu::read(Journal j,uint64_t now){
    known_=true;if(j.unchanged){journal_.version=j.version;return;}
    if(!since_){since_=j.seen;looked_=told_=j.seen;}
    journal_=std::move(j);check(now);}
// What he is asked about may have changed under the question.
void Menu::check(uint64_t now){
    if(!ask_)return;
    const auto& a=ask_->act;bool good=true;
#ifndef MUTANT_GROUPMENU_STALE
    if(a.is==Act::Is::Fetch)for(auto& [id,items]:a.batches){const auto b=std::find_if(journal_.waiting.begin(),journal_.waiting.end(),[&](const Batch& x){return x.id==id;});good=good&&b!=journal_.waiting.end();
        if(good)for(auto n:items)good=good&&std::any_of(b->items.begin(),b->items.end(),[&](const Item& x){return x.n==n;});}
    if(a.is==Act::Is::Aside)for(auto& id:a.ids)good=good&&journal_.fetched.count(id);
    if(a.is==Act::Is::Answer)good=std::any_of(story_.asks.begin(),story_.asks.end(),[&](const Story::Ask& q){return q.mission==a.mission&&q.party==a.party&&q.nonce==a.nonce&&q.mine==(a.key=="back"?"asker":"can_answer");});
    if(a.is==Act::Is::Go)good=std::any_of(people_.begin(),people_.end(),[&](const Person& x){return x.go==a.key;});
    if(a.is==Act::Is::Wish&&a.wish)good=bool(standing(turn_,a.wish))&&(a.wish->say=="undo"||!turn_.kind.empty());
    if(a.is==Act::Is::Undo)good=std::any_of(journal_.lines.begin(),journal_.lines.end(),[&](const Line& l){return l.id==a.line&&l.undo;});
#endif
    if(!good){ask_.reset();say("That has changed in the meantime.",now);}}
std::vector<const Line*> Menu::recent() const {
    std::vector<const Line*> out;if(!since_)return out;
    for(auto& l:journal_.lines)
#ifndef MUTANT_GROUPMENU_OLD
        if(l.id>*since_)
#endif
#ifndef MUTANT_GROUPMENU_OWN_DOING
            if(!l.mine||l.kind=="gear")
#endif
                out.push_back(&l);
    return out;}
std::set<int64_t> Menu::orders() const {std::set<int64_t> s;for(auto& l:journal_.lines){if(l.order)s.insert(l.order);s.insert(l.orders.begin(),l.orders.end());}for(auto& d:server_.deliveries)s.insert(d.mission);for(auto* v:{&turn_.gained,&turn_.lost})s.insert(v->begin(),v->end());if(turn_.back)s.insert(turn_.back->again.begin(),turn_.back->again.end());return s;}
size_t Menu::news() const {size_t n=0;for(auto* l:recent())n+=l->id>told_;return n;}
size_t Menu::waits() const {size_t n=0;for(auto& b:journal_.waiting)n+=b.items.size();return n;}
std::vector<Menu::Page> Menu::pages() const {std::vector<Page> v;if(group_)v={Page::Away,Page::Cargo};if(hasStory_)v.push_back(Page::Story);if(hasPeople_)v.push_back(Page::Players);if(group_)v.push_back(Page::History);if(!settings_.empty())v.push_back(Page::Settings);if(hasStatus_)v.push_back(Page::Status);return v;}
bool Menu::has(Page p) const {const auto v=pages();return std::find(v.begin(),v.end(),p)!=v.end();}
void Menu::open(){
    shown_=true;ask_.reset();cardDone_=true;sayUntil_=0;
    // On a question that waits for him; on what is new; else on what waits for him.
#ifndef MUTANT_GROUPMENU_QUESTION_LATER
    if(std::any_of(story_.asks.begin(),story_.asks.end(),[](const Story::Ask& a){return a.mine=="can_answer";}))turn(Page::Story);
    else
#endif
    if(news())turn(Page::Away);else if(group_&&page_==Page::Away&&recent().empty())turn(Page::Cargo);
}
bool Menu::open(Page p){
    if(!has(p))return false;
    shown_=true;cardDone_=true;sayUntil_=0;turn(p);return true;}
void Menu::turn(Page p){if(page_==Page::Away&&p!=Page::Away)looked_=told_;page_=p;ask_.reset();}
Act Menu::step(){
    if(!shown_||page_!=Page::Away||!known_)return {};
    uint64_t top=0;for(auto& l:journal_.lines)top=std::max(top,l.id);
    if(top<=told_)return {};
    told_=top;Act a;a.is=Act::Is::Seen;a.line=top;return a;}
// ---- The rows
Menu::Offer Menu::undo(const Line& l) const {
    Offer o;o.text="Take it back";o.act.is=Act::Is::Undo;o.act.line=l.id;overlay::Menu::Detail d;d.ask=true;d.title="Take it back?";d.icon=icons::Undo;d.tint=Sky;
    d.text="It then waits for you on the page Cargo. You fetch it from there.";d.facts={{"What",times(item(l.hash),l.undo)}};
    d.points={"It has the condition it had.","This works once for each thing, within a week."};if(l.kind=="lost")d.points.push_back("If somebody has found it by now, it stays theirs.");
    o.ask=std::move(d);return o;}
Menu::Entry Menu::entry(const Line& l,uint64_t now) const {
    Entry e;e.id="l"+num(int64_t(l.id));const auto look=lookOf(l.kind);const auto s=std::max<int64_t>(0,int64_t(now/1000)-l.at);
    e.row.text=sentence(l);e.row.icon=look.icon;e.row.tint=look.tint;e.row.side=ago(s);e.row.fresh=l.id>looked_&&(!l.mine||l.kind=="gear");e.row.quiet=l.undone;
    auto& d=e.detail;d.title=e.row.text;d.text=about(l);d.icon=look.icon;d.tint=look.tint;
    if(l.hash){const auto what=times(item(l.hash),l.count);part(e.row.sub,what);d.facts.push_back({"What",what});}
    if(const auto o=order(l.order);!o.empty()){part(e.row.sub,o);d.facts.push_back({"Order",o});}
    if(l.kind=="gear"){if(l.kept)d.facts.push_back({"With you",num(l.kept)});if(l.made)d.facts.push_back({"Brought back",num(l.made)});if(l.waiting)d.facts.push_back({"Waiting for you",num(l.waiting)});
        if(l.kept+l.made)part(e.row.sub,num(l.kept+l.made)+" things");
        if(l.waiting)part(e.row.sub,num(l.waiting)+" wait for you");
        if(l.waiting){Offer o;o.text="See what waits for you";o.to=Page::Cargo;e.offers.push_back(o);}}
    if(!l.orders.empty()){size_t n=0;for(auto m:l.orders){const auto o=order(m);if(o.empty())continue;if(n<8)d.points.push_back(o);if(n<2)part(e.row.sub,o);++n;}
        if(n>2)part(e.row.sub,num(int64_t(n-2))+" more");
        if(n>8)d.points.push_back(num(int64_t(n-8))+" more");}
    d.facts.push_back({"When",ago(s)});
    if(l.undone){part(e.row.sub,"taken back");d.facts.push_back({"Taken back","yes"});}
    if(l.undo>0){d.tint=Sky;e.offers.push_back(undo(l));}   // (a grey button would look like one that does nothing)
    else if(!l.mine&&(l.kind=="taken"||l.kind=="stolen"||l.kind=="dropped")){Offer o;o.text="See where your cargo is";o.to=Page::Cargo;e.offers.push_back(o);}
    return e;}
std::vector<Menu::Entry> Menu::away(uint64_t now) const {
    static const char* const heads[]={"The story","Your cargo","Your own things"};std::vector<Entry> out;const auto lines=recent();
    for(int p=0;p<3;++p){bool first=true;for(auto* l:lines)if(partOf(*l)==p){out.push_back(entry(*l,now));if(std::exchange(first,false))out.back().row.head=heads[p];}}
    return out;}
namespace {
constexpr size_t Named=3;                                                                       // so many orders of one kind are named in a preview
const char* const AtNext="This is what happens at your next start:";
}
// What the group's story asks of him at the next start.
std::optional<Menu::Entry> Menu::ahead() const {
    const auto& t=turn_;if(t.kind.empty())return {};
    Entry e;e.id="next";e.row.head="Your next start";e.row.icon=icons::Route;const std::string who=t.name.empty()?"Another player":t.name;auto& d=e.detail;
    const auto list=[&](std::vector<std::string>& to,const char* before,const world::groupstory::Orders& v){size_t n=0;for(auto m:v){if(n++==Named){to.push_back(std::string(before)+num(int64_t(v.size()-Named))+" more");break;}const auto o=order(m);to.push_back(before+(o.empty()?"Order No. "+num(world::groupstory::number(m)):o));}};
    if(t.kind=="split"){e.row.text="Your group's story has split";e.row.sub="The owner of the server chooses";e.row.tint=Gold;d={e.row.text,"There are two versions of the group's story now. The owner of the server chooses which one goes on.",e.row.icon,Gold,{},{},false,{}};return e;}
    const bool yes=wish_&&wish_->say=="yes",no=wish_?wish_->say=="no":t.kind=="own";
    e.row.text=t.kind=="ahead"?who+" is further on in the story":t.kind=="moved"?"The group goes on from another save":"You play on from your own save";
    e.row.sub=yes?"You go along at your next start":no?"You stay on your own save":"Not decided yet";e.row.tint=yes?Good:no?Grey:Gold;e.row.fresh=!yes&&!no;
    d.title=e.row.text;d.icon=e.row.icon;d.tint=e.row.tint;d.text=yes?"At your next start you go on from the group's save. Until then nothing changes.":no?"The group's save is there whenever you want to go along.":"You can decide it here. Otherwise you are asked at your next start.";
    d.facts={{"The group's save is from",who}};if(!t.title.empty())d.facts.push_back({"It is at",t.title});
    list(d.points,"Finished there: ",t.gained);list(d.points,"Not finished there: ",t.lost);
    if(!t.sure)d.points.push_back("You have played on since this was last compared, so you may have finished some of it yourself.");
    groupmenu::Wish w{t.of,"yes",{},t.epoch,t.generation};Act act;act.is=Act::Is::Wish;
    Offer go;go.text="Go along at my next start";go.yes="Go along";go.act=act;go.act.wish=w;overlay::Menu::Detail q;q.ask=true;q.title="Go along at your next start?";q.icon=e.row.icon;q.tint=Good;q.text=AtNext;
    q.points.push_back("You go on from the save of "+who+".");list(q.points,"Finished then: ",t.gained);list(q.points,"To do again: ",t.lost);
    q.points.push_back("Likes, porter grade and finished side orders are theirs from then on.");
    q.points.push_back(t.gear=="own"?"Your own gear and your lockers stay yours.":t.gear=="both"?"You get the gear of that save and your own besides.":t.gear=="save"?"You play with the gear of that save. Yours waits for you on the page Cargo.":"You play with the gear of that save. Yours stays in your own save.");
    q.points.push_back("Your own save is kept. You can go back to it from the page History.");go.ask=std::move(q);
    Offer stay;stay.text="Stay on my own save";w.say="no";stay.act=act;stay.act.wish=w;Offer open;open.text="Decide it later";open.act=act;
    if(!yes)e.offers.push_back(std::move(go));
    if(!no)e.offers.push_back(std::move(stay));
    if(wish_&&wish_->say!="undo")e.offers.push_back(std::move(open));
    return e;}
// The save he had before he went along with the group's: it can come back.
std::optional<Menu::Entry> Menu::before(uint64_t now) const {
    if(!turn_.back)return {};
    const auto& b=*turn_.back;const bool on=wish_&&wish_->say=="undo";const auto s=std::max<int64_t>(0,clock_+int64_t(now/1000)-b.at);
    Entry e;e.id="back";e.row={};e.row.head="Your own save";e.row.icon=icons::Undo;e.row.tint=on?Good:Sky;e.row.text=b.by.empty()?"You went on from the group's save":"You went on from the save of "+b.by;e.row.sub=on?"You go back at your next start":"Your own save is kept";e.row.side=ago(s);
    auto& d=e.detail;d={e.row.text,on?"At your next start you are back on your own save. Until then nothing changes.":"Your own save from before is kept. You can go back to it.",icons::Undo,e.row.tint,{},{},false,{}};
    if(!b.title.empty())d.facts.push_back({"Your save is at",b.title});
    d.facts.push_back({"When",ago(s)});
    Act act;act.is=Act::Is::Wish;
    if(on){Offer o;o.text="Do not go back";o.act=act;e.offers.push_back(std::move(o));return e;}
    Offer o;o.text="Go back to my own save";o.yes="Go back";o.act=act;o.act.wish=groupmenu::Wish{turn_.of,"undo",b.of,0,0};overlay::Menu::Detail q;q.ask=true;q.title="Go back to your own save?";q.icon=icons::Undo;q.tint=Sky;q.text=AtNext;q.facts=d.facts;
    q.points={"You go on from your own save, as it was before you went along."};
    size_t n=0;for(auto m:b.again){if(n++==Named){q.points.push_back("To do again: "+num(int64_t(b.again.size()-Named))+" more");break;}const auto t=order(m);q.points.push_back("To do again: "+(t.empty()?"Order No. "+num(world::groupstory::number(m)):t));}
    q.points.push_back("The save you play now is kept, too.");o.ask=std::move(q);e.offers.push_back(std::move(o));return e;}
// The orders under way with their cases and who has them, and before them the questions that wait for an answer.
std::vector<Menu::Entry> Menu::tale() const {
    std::vector<Entry> out;const auto who=[](const std::string& n){return n.empty()?std::string("Another player"):n;};
    const auto named=[&](int64_t m){auto t=order(m);if(!t.empty())return t;for(auto& o:story_.orders)if(o.mission==m)return !o.name.empty()?o.name:o.number>=0?"Order No. "+num(o.number):std::string("An order");return std::string("An order");};
    bool first=true;
    for(auto& a:story_.asks){
        Entry e;e.id="q"+num(a.mission)+"/"+num(a.party)+"/"+num(a.nonce);const bool own=a.mine=="asker",open=a.mine=="can_answer";if(std::exchange(first,false))e.row.head="Questions";
        e.row.text=own?"You asked to finish an order early":who(a.by)+" wants to finish an order early";e.row.icon=icons::Message;e.row.tint=open?Gold:Grey;e.row.fresh=open;e.row.side=num(a.left)+" s";
        part(e.row.sub,named(a.mission));if(a.of)part(e.row.sub,num(a.agreed)+" of "+num(a.of)+" agreed");if(a.mine=="answered")part(e.row.sub,"You have answered");
        auto& d=e.detail;d.title=e.row.text;d.text="If everybody agrees, the order ends without the cases that are missing.";d.icon=icons::Message;d.tint=e.row.tint;d.facts={{"Order",named(a.mission)},{"Missing cases",num(a.missing)}};
        if(a.of)d.facts.push_back({"Agreed",num(a.agreed)+" of "+num(a.of)});
        d.facts.push_back({"Time left",num(a.left)+" s"});
        Act act;act.is=Act::Is::Answer;act.mission=a.mission;act.party=a.party;act.nonce=a.nonce;
        if(open){Offer yes;yes.text="Agree";yes.act=act;yes.act.key="yes";yes.yes="Agree";overlay::Menu::Detail q;q.ask=true;q.title="Agree to finish early?";q.icon=icons::Tick;q.tint=Good;q.text="This is what happens:";q.facts=d.facts;
            q.points={"Once everybody has agreed, "+who(a.by)+" can hand in without the missing cases.","The order is then finished for the whole group.","It cannot be taken back afterwards."};yes.ask=std::move(q);e.offers.push_back(std::move(yes));
            Offer no;no.text="Do not agree";no.act=act;no.act.key="no";e.offers.push_back(std::move(no));}
        else if(own){Offer back;back.text="Take the question back";back.act=act;back.act.key="back";e.offers.push_back(std::move(back));}
        out.push_back(std::move(e));}
    if(auto e=ahead())out.push_back(std::move(*e));
    for(int here=1;here>=0;--here){first=true;for(auto& o:story_.orders)if(o.here==(here==1)){
        Entry e;e.id="o"+num(o.mission);if(std::exchange(first,false))e.row.head=here?"Under way":"What the others are on";
        std::string on,there;size_t others=0,ready=0;for(auto& w:o.who){if(w.ready)++ready;if(!w.you){++others;if(!on.empty())on+=", ";on+=who(w.name);}if(w.ready){if(!there.empty())there+=", ";there+=w.you?"You":who(w.name);}}
        e.row.text=named(o.mission);e.row.icon=icons::Delivery;e.row.tint=!here?Grey:o.total>0&&o.delivered>=o.total?Good:Gold;
        if(o.total>0)part(e.row.sub,num(o.delivered)+" of "+num(o.total)+" delivered");
        if(others)part(e.row.sub,"With "+on);
        if(o.metres>=0)e.row.side=metres(o.metres);
        auto& d=e.detail;d.title=e.row.text;d.icon=e.row.icon;d.tint=e.row.tint;
        const bool alone=o.why.rfind("not_shared",0)==0||o.why=="multiple_destinations";                        // the game of each knows it only for himself
        d.text=!here?"You have not taken this order.":alone?"Everybody plays this order on their own.":others?"You play it together. What one of you delivers counts for all of you.":"Nobody else has taken it yet.";
        if(o.total>0)d.facts.push_back({"Delivered",num(o.delivered)+" of "+num(o.total)});
        if(others)d.facts.push_back({"On it with you",on});
        if(!there.empty())d.facts.push_back({"At the destination",there});
        if(o.metres>=0)d.facts.push_back({"How far",e.row.side});
        const auto cases=[](int n){return n==1?std::string(" 1 of its cases"):" "+num(n)+" of its cases";};
        if(o.mine)d.points.push_back("You have"+cases(o.mine)+".");
        for(auto& [n,c]:o.with)d.points.push_back(who(n)+" has"+cases(c)+".");
        if(o.lying)d.points.push_back(o.lying==1?"1 of its cases lies out there.":num(o.lying)+" of its cases lie out there.");
        if(o.mules)d.points.push_back("MULEs have"+cases(o.mules)+".");
        if(o.pickUp)d.points.push_back(o.byItself?"The others have handed in your cases too. It is finished for you in a moment.":"The others have handed in your cases too. Yours still lie at the destination.");
        if(here){if(o.why=="multiple_destinations")d.points.push_back("It goes to several places, so everybody delivers their own cases.");
            else if(o.why=="not_shared:single_case")d.points.push_back("It has a single case, so everybody delivers their own.");
            else if(o.why=="not_shared:sharing_off")d.points.push_back("Orders are not shared on this server.");
            else if(o.why=="waiting_for_players")d.points.push_back("It ends once all of you are at the destination: "+num(int64_t(ready))+" of "+num(int64_t(o.who.size()))+" are there.");}
        if(here&&o.at){Offer w;const bool now=way_==e.id;w.text=now?"Stop showing the way":"Show me the way";w.act.is=now?Act::Is::NoWay:Act::Is::Way;w.act.ids={e.id};w.act.at=o.at;w.act.name=e.row.text;e.offers.push_back(std::move(w));}
        if(o.mine||o.lying||o.mules||!o.with.empty()){Offer w;w.text="See where your cargo is";w.to=Page::Cargo;e.offers.push_back(std::move(w));}
        out.push_back(std::move(e));}}
    return out;}
std::vector<Menu::Entry> Menu::history(uint64_t now) const {
    std::vector<Entry> out;if(auto e=before(now))out.push_back(std::move(*e));
    std::string last;for(auto& l:journal_.lines){out.push_back(entry(l,now));const std::string h=when(std::max<int64_t>(0,int64_t(now/1000)-l.at));if(h!=last)out.back().row.head=last=h;out.back().row.fresh=false;}
    return out;}
// What fetching these would do, from what the server says about them.
Menu::Offer Menu::fetch(const std::vector<std::pair<const Batch*,const Item*>>& v,bool all) const {
    Offer o;o.text=all?"Fetch everything":"Fetch it";o.yes="Fetch";o.act.is=Act::Is::Fetch;size_t back=0,place=0,locker=0;double kg=0;bool weighed=bool(names_.weight);
    for(auto& [b,i]:v){if(!b->ready)continue;
        if(o.act.batches.empty()||o.act.batches.back().first!=b->id){auto k=std::find_if(o.act.batches.begin(),o.act.batches.end(),[&,id=b->id](auto& x){return x.first==id;});if(k==o.act.batches.end())o.act.batches.push_back({b->id,{}});else std::iter_swap(k,o.act.batches.end()-1);}
        o.act.batches.back().second.push_back(i->n);
        if(i->where=="shelf"){++locker;continue;}   // it is not carried
        (i->slot?place:back)+=1;const double w=weighed?names_.weight(i->hash,i->amount):-1;if(w<0)weighed=false;else kg+=w;}
    const auto n=back+place+locker;if(!n){o.act={};o.why="Your game is still putting it away. Try again in a moment.";return o;}
    overlay::Menu::Detail d;d.ask=true;d.title=n==1?"Fetch it?":"Fetch "+num(int64_t(n))+" things?";d.icon=icons::Crate;d.tint=Sky;d.text="This is what happens:";
    if(weighed&&back+place)d.facts.push_back({"You carry more",kilos(kg)});
    if(back)d.points.push_back(back==1?"1 thing comes onto your back.":num(int64_t(back))+" things come onto your back.");
    if(place)d.points.push_back(place==1?"1 thing comes to where you wore it.":num(int64_t(place))+" things come to where you wore them.");
    if(locker)d.points.push_back(locker==1?"1 thing goes back into its private locker.":num(int64_t(locker))+" things go back into their private lockers.");
    if(back)d.points.push_back("What does not fit lies at your feet.");
    d.points.push_back("You can put it back afterwards.");o.ask=std::move(d);return o;}
std::vector<Menu::Entry> Menu::cargo(uint64_t now) const {
    std::vector<Entry> out;using List=std::vector<std::pair<const Batch*,const Item*>>;
    // What waits: the same things in one row.
    List every;struct Same { std::string id;List of; };std::vector<Same> rows;
    for(auto& b:journal_.waiting)for(auto& i:b.items){every.push_back({&b,&i});const auto id="w"+num(i.hash)+(i.where=="shelf"?"s"+i.carrier:i.slot?"b":"p")+(b.ready?"":"-")+item(i.hash,i.amount);
        auto r=std::find_if(rows.begin(),rows.end(),[&](auto& x){return x.id==id;});if(r==rows.end()){rows.push_back({id,{}});r=rows.end()-1;}r->of.push_back({&b,&i});}
    for(auto& r:rows){Entry e;e.id=r.id;const auto& [b,i]=r.of[0];e.row.icon=icons::Crate;e.row.tint=Sky;e.row.text=times(item(i->hash,i->amount),int64_t(r.of.size()));if(&r==&rows[0])e.row.head="Waiting for you";
        const std::string from=b->how=="undo"?"Taken back":b->how=="back"?"You put it back":b->how=="own"||b->how=="own-waits"?"From before you went on with the group":"Put aside when you joined";
        part(e.row.sub,from);if(i->where=="shelf")part(e.row.sub,"From a private locker");e.row.side=ago(std::max<int64_t>(0,int64_t(now/1000)-b->at));
        e.detail={e.row.text,"The server keeps it for you until you fetch it.",icons::Crate,Sky,{{"From",from}},{},false,{}};
        double kg=0;if(names_.weight){for(auto& x:r.of){const double w=names_.weight(x.second->hash,x.second->amount);kg=w<0||kg<0?-1:kg+w;}if(kg>0)e.detail.facts.push_back({"Weight",kilos(kg)});}
        e.offers.push_back(fetch(r.of,false));if(every.size()>r.of.size())e.offers.push_back(fetch(every,true));
        out.push_back(std::move(e));}
    // Where the rest is.
    struct Place { Thing::Is is;const char* head;uint16_t icon;uint32_t tint;const char* text; };
    static const Place places[]={{Thing::Is::With,"With you",icons::Person,Good,"You carry it."},{Thing::Is::Vehicle,"With you",icons::Truck,Good,"It is in your vehicle."},{Thing::Is::Locker,"In your private lockers",icons::Depot,Sky,"You find it at the terminal there."},
        {Thing::Is::Other,"Others have it",icons::People,Gold,"They can hand it in, or give it back to you."},{Thing::Is::Ground,"Lying out there",icons::Pin,Gold,"Anybody can pick it up."},{Thing::Is::Mule,"Taken by MULEs",icons::Mule,Bad,"MULEs bring what they take to their camp. You can get it back there."}};
    const char* last="";
    for(auto& p:places){std::vector<std::pair<std::string,std::vector<const Thing*>>> same;
        for(auto& t:things_)if(t.is==p.is){const auto id="t"+num(int(t.is))+"/"+num(t.hash)+"/"+num(t.order)+"/"+t.who+"/"+t.place+"/"+item(t.hash,t.amount)+(t.is==Thing::Is::Ground?"/"+t.id:std::string());   // what lies about lies in different places
            auto r=std::find_if(same.begin(),same.end(),[&](auto& x){return x.first==id;});if(r==same.end()){same.push_back({id,{}});r=same.end()-1;}r->second.push_back(&t);}
        for(auto& [id,v]:same){Entry e;e.id=id;const Thing& t=*v[0];e.row.icon=p.icon;e.row.tint=p.tint;e.row.text=times(item(t.hash,t.amount),int64_t(v.size()));if(std::string(last)!=p.head)e.row.head=last=p.head;
            auto& d=e.detail;d={e.row.text,t.is==Thing::Is::Ground&&t.order?"Your order needs it.":p.text,p.icon,p.tint,{},{},false,{}};
            if(!t.who.empty()){part(e.row.sub,t.who);d.facts.push_back({"Who has it",t.who});}
            if(!t.place.empty()){part(e.row.sub,t.place);d.facts.push_back({"Where",t.place});}
            if(t.is==Thing::Is::Vehicle)part(e.row.sub,"In your vehicle");
            if(const auto o=order(t.order);!o.empty()){part(e.row.sub,o);d.facts.push_back({"Order",o});}
            double kg=0;if(names_.weight){for(auto* x:v){const double w=names_.weight(x->hash,x->amount);kg=w<0||kg<0?-1:kg+w;}if(kg>0)d.facts.push_back({"Weight",kilos(kg)});}
            if(t.metres>=0&&t.is!=Thing::Is::With&&t.is!=Thing::Is::Vehicle){e.row.side=metres(t.metres);d.facts.push_back({"How far",e.row.side});}
            // What he fetched by mistake.
            Act back;back.is=Act::Is::Aside;for(auto* x:v)
#ifndef MUTANT_GROUPMENU_ASIDE_ALL
                if(journal_.fetched.count(x->id))
#endif
                    back.ids.push_back(x->id);
            if((t.is==Thing::Is::With||t.is==Thing::Is::Vehicle||t.is==Thing::Is::Locker)&&!back.ids.empty()&&t.is!=Thing::Is::Vehicle){Offer o;o.text=o.yes="Put it back";o.act=back;overlay::Menu::Detail q;q.ask=true;q.title="Put it back?";q.icon=icons::Undo;q.tint=Sky;q.text="It waits for you again, as before you fetched it.";
                q.facts={{"What",times(item(t.hash,t.amount),int64_t(back.ids.size()))}};q.points={"It leaves your back at once.","You can fetch it again whenever you like."};if(t.is==Thing::Is::Locker)q.points[0]="It leaves your locker at once.";
                o.ask=std::move(q);e.offers.push_back(std::move(o));}
            if(t.at&&(t.is==Thing::Is::Ground||t.is==Thing::Is::Other||t.is==Thing::Is::Mule)){Offer o;const bool on=!t.id.empty()&&t.id==way_;o.text=on?"Stop showing the way":"Show me the way";o.act.is=on?Act::Is::NoWay:Act::Is::Way;o.act.ids={t.id};o.act.at=t.at;o.act.name=e.row.text;e.offers.push_back(std::move(o));}
            out.push_back(std::move(e));}}
    // What can still be taken back.
    bool first=true;for(auto& l:journal_.lines)if(l.undo>0){Entry e=entry(l,now);e.id="u"+e.id;e.row.fresh=false;if(std::exchange(first,false))e.row.head="Used up or lost";out.push_back(std::move(e));}
    return out;}
std::vector<Menu::Entry> Menu::switches() const {
    namespace ms=world::menusettings;std::vector<Entry> out;std::string part;
    for(auto& s:settings_){
        Entry e;e.id=s.key;e.row.text=s.name;e.row.icon=icons::Gear;const bool onOff=ms::isSwitch(s),on=onOff&&s.value=="1";const auto now=ms::option(s,s.value);if(!now)continue;
        if(std::exchange(part,s.part)!=s.part)e.row.head=s.part;
        e.row.tint=s.host?Grey:onOff&&!on?Grey:Good;e.row.quiet=s.host;if(onOff)e.row.on=on;else e.row.sub=now->label;
        if(s.waits)e.row.sub=e.row.sub.empty()?"From the next start on":e.row.sub+"|From the next start on";
        e.detail={s.name,now->text,icons::Gear,e.row.tint,{{s.waits?"From the next start on":"Now",onOff?std::string(on?"On":"Off"):now->label}},{},false,{}};
        // What the others of its values would do.
        // Those that do the same are one point (17 suit colours).
        std::vector<std::pair<std::string,std::string>> others;
        for(auto& o:s.options)if(o.value!=s.value){
            auto i=std::find_if(others.begin(),others.end(),[&](auto& x){return x.second==o.text;});
#ifdef MUTANT_GROUPMENU_VALUES_APART
            i=others.end();
#endif
            const std::string label=onOff?on?"Off":"On":o.label;
            if(i==others.end())others.push_back({label,o.text});else i->first+=", "+label;}
        for(auto& [labels,text]:others)e.detail.points.push_back(labels+": "+text);
        if(s.host)e.detail.points.push_back("The host of this group decides this.");
        else{
            const auto at=size_t(now-s.options.data());const auto& next=s.options[(at+1)%s.options.size()];
            const auto to=[&](const ms::Option& v,std::string text){Offer o;o.text=std::move(text);o.act.is=Act::Is::Set;o.act.key=s.key;o.act.value=v.value;e.offers.push_back(std::move(o));};
            if(onOff)to(next,on?"Switch it off":"Switch it on");
            else{to(next,"Change to: "+next.label);if(s.options.size()>2){const auto& last=s.options[(at+s.options.size()-1)%s.options.size()];to(last,"Change to: "+last.label);}}}
        out.push_back(std::move(e));}
    return out;}
// ---- Who else plays here, and on what kind of server
std::vector<Person> peopleOf(std::vector<Person> seen,const std::vector<std::string>& online,const std::string& self){
    std::map<std::string,int> known;for(auto& p:seen)++known[p.name];
#ifndef MUTANT_GROUPMENU_HIMSELF
    if(!self.empty())++known[self];
#endif
    for(auto& n:online){if(n.empty())continue;
#ifndef MUTANT_GROUPMENU_PERSON_TWICE
        if(auto i=known.find(n);i!=known.end()&&i->second>0){--i->second;continue;}
#endif
        Person p;p.name=n;seen.push_back(std::move(p));}
    return seen;}
std::vector<Menu::Entry> Menu::players() const {
    std::vector<Entry> out;std::string head;
    const auto under=[&](Entry& e,const char* h){if(head!=h)e.row.head=head=h;};
    for(bool nearby:{true,false})for(auto& p:people_)if(p.nearby==nearby){
        Entry e;e.id=p.id.empty()?"n"+p.name:p.id;under(e,nearby?"Near you":"On this server");const bool here=p.metres>=0&&!p.otherArea;
        e.row.text=p.name.empty()?"A porter":p.name;e.row.icon=icons::Person;e.row.tint=p.tint?p.tint:nearby?Good:Sky;e.row.quiet=!nearby&&!here;
        if(here)e.row.side=metres(p.metres);
        part(e.row.sub,p.state);if(here)part(e.row.sub,p.heading);if(p.otherArea)part(e.row.sub,"In another region");
        auto& d=e.detail;d.title=e.row.text;d.icon=icons::Person;d.tint=e.row.tint;
        if(here)d.facts.push_back({"How far",metres(p.metres)});
        if(here&&!p.heading.empty())d.facts.push_back({"Which way",p.heading});
        if(!p.state.empty())d.facts.push_back({"Now",p.state});
        if(p.otherArea)d.text="They are in another region. The way there cannot be shown.";else if(!here)d.text="Where they are is not known.";
        if(here&&p.at&&!p.id.empty()){Offer o;const bool on=way_==p.id;o.text=on?"Stop showing the way":"Show me the way";o.act.is=on?Act::Is::NoWay:Act::Is::Way;o.act.ids={p.id};o.act.at=p.at;o.act.name=e.row.text;e.offers.push_back(std::move(o));}
        if(!p.go.empty()){Offer o;o.text=o.yes="Go to them";o.act.is=Act::Is::Go;o.act.key=p.go;o.act.name=e.row.text;overlay::Menu::Detail q;q.ask=true;q.title="Go to them?";q.icon=icons::Walk;q.tint=Sky;q.text="You are set down next to them at once.";q.facts={{"To",e.row.text}};
            q.points={"You must stand on your own feet, not in a vehicle.","This server may let you take only little cargo along."};o.ask=std::move(q);e.offers.push_back(std::move(o));}
        if(p.watch){Offer o;o.text="Watch them";o.act.is=Act::Is::Watch;o.act.ids={p.id};o.act.name=e.row.text;d.points.push_back("While you watch, your own porter stands still. Esc brings you back.");e.offers.push_back(std::move(o));}
        out.push_back(std::move(e));}
    for(auto& t:server_.deliveries){Entry e;e.id="d"+num(t.mission);under(e,"Deliveries under way");e.row.text=order(t.mission);if(e.row.text.empty())e.row.text=t.number>=0?"Order No. "+num(t.number):std::string("An order");e.row.icon=icons::Delivery;e.row.tint=t.premium?Gold:Sky;
        std::string who;for(auto& w:t.who)who+=(who.empty()?"":" & ")+w;part(e.row.sub,who);if(t.mine)part(e.row.sub,"You are on it too");
        auto& d=e.detail;d.title=e.row.text;d.icon=icons::Delivery;d.tint=e.row.tint;d.facts.push_back({"Who",who});if(t.cargo>=0)d.facts.push_back({"Cases",num(t.cargo)});if(t.premium)d.facts.push_back({"Premium","yes"});
        if(t.mine)d.points.push_back("You are on it too");out.push_back(std::move(e));}
    {Entry e;e.id="server";under(e,"This server");using S=groupmenu::Server::Is;auto& s=server_;e.row.icon=icons::Link;e.row.tint=s.is==S::Silent?Bad:Violet;
        e.row.text=s.is==S::None?"No server":s.is==S::Asking?"Asking the server...":s.is==S::Silent?"The server does not answer":s.name.empty()?"This server":s.name;
        if(s.is==S::Read){if(s.online>=0)e.row.side=num(s.online)+" online";}
        e.detail={e.row.text,s.is==S::Silent?"It is asked again in a moment.":"",e.row.icon,e.row.tint,{},{},false,{}};
        if(s.is==S::Read){auto& f=e.detail.facts;if(!s.preset.empty())f.push_back({"Kind of rules",s.preset});if(s.online>=0)f.push_back({"Players now",num(s.online)});if(s.limit)f.push_back({"Players known",num(s.known)+" of "+num(s.limit)});}
        out.push_back(std::move(e));}
    // A page of the statistics: its name, what is counted, and a line for each place; his own when the others' are private.
    size_t n=0;for(auto& t:server_.boards){std::vector<std::string> lines;for(size_t at=0;at<=t.size();){const auto end=std::min(t.find('\n',at),t.size());lines.push_back(t.substr(at,end-at));at=end+1;}
        if(lines.size()<2)continue;
        Entry e;e.id="b"+num(int64_t(n++));under(e,"Statistics");const bool own=lines[0].rfind("Your statistics",0)==0;e.row.text=own?"Your statistics":lines[1];e.row.icon=icons::Trophy;e.row.tint=Gold;
        if(!own&&lines.size()>2)e.row.sub=lines[2];
        e.detail={e.row.text,own?lines[1]:"",icons::Trophy,Gold,{},{lines.begin()+2,lines.end()},false,{}};out.push_back(std::move(e));}
    n=0;for(auto& t:server_.rules){if(t.empty())continue;Entry e;e.id="r"+num(int64_t(n++));under(e,"Its rules");e.row.text=t;e.row.icon=icons::Note;e.row.tint=Grey;e.detail={"Rule",t,icons::Note,Grey,{},{},false,{}};out.push_back(std::move(e));}
    return out;}
// ---- What the mod does in this game: first what does not work, then what waits, then what is on
std::vector<Menu::Entry> Menu::parts() const {
    std::vector<Entry> out;using P=Part::Is;const auto& s=status_;const auto broken=std::count_if(s.parts.begin(),s.parts.end(),[](const Part& x){return x.is==P::Broken;});
    {Entry e;e.id="mod";e.row.text=s.version.empty()?"OpenStrand":s.version;e.row.icon=broken?icons::Warn:icons::Tick;e.row.tint=broken?Bad:Good;e.row.sub=broken?broken==1?"1 thing does not work":num(broken)+" things do not work":"Everything works";
        auto& d=e.detail;d.title=e.row.text;d.text=e.row.sub+".";d.icon=e.row.icon;d.tint=e.row.tint;
        d.facts.push_back({"How you play",s.mode});d.facts.push_back({"Server",!s.server?"None":s.online?s.kind.empty()?"Connected":s.kind:"Not connected"});
        if(s.server&&s.online){if(s.ping>=0)d.facts.push_back({"Ping",num(s.ping)+" ms"});if(s.players>=0)d.facts.push_back({"Other players",num(s.players)});if(s.nearby>=0)d.facts.push_back({"Near you",num(s.nearby)});}
        out.push_back(std::move(e));}
    std::string head;
    const auto add=[&](const Part& p,const std::string& h,uint32_t tint,uint16_t icon){Entry e;e.id=p.key;if(head!=h)e.row.head=head=h;e.row.text=p.name;e.row.icon=icon;e.row.tint=tint;e.row.quiet=p.is==P::Waiting;e.row.sub=p.is==P::On?p.now:p.reason;
        e.detail={p.name,p.about,icon,tint,{},{},false,{}};if(!p.reason.empty()&&p.is!=P::On)e.detail.points.push_back(p.reason);if(!p.now.empty())e.detail.points.push_back(p.now);out.push_back(std::move(e));};
#ifndef MUTANT_GROUPMENU_BROKEN_LAST
    for(auto& p:s.parts)if(p.is==P::Broken)add(p,"Not working",Bad,icons::Warn);
#endif
    for(auto& p:s.parts)if(p.is==P::Waiting)add(p,"Waiting for something",Gold,icons::Clock);
    std::vector<std::string> groups;for(auto& p:s.parts)if(p.is==P::On&&std::find(groups.begin(),groups.end(),p.group)==groups.end())groups.push_back(p.group);
    for(auto& g:groups)for(auto& p:s.parts)if(p.is==P::On&&p.group==g)add(p,g,Good,icons::Tick);
#ifdef MUTANT_GROUPMENU_BROKEN_LAST
    for(auto& p:s.parts)if(p.is==P::Broken)add(p,"Not working",Bad,icons::Warn);
#endif
    return out;}
// Those the running game looks at all the time, or takes over by itself (Runtime::settingNow).
bool countsNow(const std::string& key){
    static const std::set<std::string> now={"skip_bt_camera","hide_tips","skip_results","skip_loading_wait","skip_known_scenes","skip_all_scenes","few_cargo_labels","no_cargo_labels","case_markers","people_on_way","suit_color"};
    return now.count(key)!=0;}
std::vector<Setting> settingsOf(std::vector<world::menusettings::Choice> all,const world::menusettings::Wishes& w,const world::menusettings::Wishes& atStart){
    std::vector<Setting> out;
    for(auto& c:all){
        Setting s;static_cast<world::menusettings::Choice&>(s)=std::move(c);s.later=!countsNow(s.key);
#ifdef MUTANT_GROUPMENU_SETTING_NOW
        s.later=false;
#endif
        // What the host decides, and what this launcher does not know, is no wish.
#ifndef MUTANT_GROUPMENU_HOSTS_SETTING
        if(const auto i=w.find(s.key);i!=w.end()&&!s.host&&world::menusettings::option(s,i->second))s.value=i->second;
#else
        if(const auto i=w.find(s.key);i!=w.end()&&world::menusettings::option(s,i->second))s.value=i->second;
#endif
        if(const auto i=atStart.find(s.key);s.later&&!s.host&&i!=atStart.end())s.waits=i->second!=s.value;
        out.push_back(std::move(s));}
    return out;}
std::vector<Menu::Entry> Menu::entries(uint64_t now) const {return page_==Page::Away?away(now):page_==Page::Cargo?cargo(now):page_==Page::Story?tale():page_==Page::Players?players():page_==Page::History?history(now):page_==Page::Settings?switches():parts();}
// The row he chose, also when others came before it or it went.
size_t Menu::chosen(const std::vector<Entry>& v) const {
    const auto i=at_.find(page_);if(i==at_.end()||v.empty())return 0;
    for(size_t n=0;n<v.size();++n)if(v[n].id==i->second.first)return n;
    return std::min(i->second.second,v.size()-1);}
void Menu::choose(const std::vector<Entry>& v,size_t n){
    if(v.empty())return;
    n=std::min(n,v.size()-1);at_[page_]={v[n].id,n};std::vector<overlay::Menu::Row> rows;for(auto& e:v)rows.push_back(e.row);first_[page_]=overlay::MenuLayout::keep(rows,n,first_[page_],room_);}
Act Menu::offer(const Entry& e,size_t n,uint64_t now){
    if(n>=e.offers.size())return {};
    const auto& o=e.offers[n];if(o.to){turn(*o.to);return {};}
    if(!o.why.empty()){say(o.why,now);return {};}
#ifndef MUTANT_GROUPMENU_NO_PREVIEW
    if(o.ask){ask_=Ask{o.act,*o.ask,o.yes.empty()?"Take it back":o.yes};return {};}
#endif
    return o.act;}
Act Menu::key(Key k,uint64_t now){
    if(!shown_)return {};
    if(ask_){   // only yes or no
        if(k==Key::Enter){auto a=ask_->act;ask_.reset();return a;}
        if(k==Key::Back)ask_.reset();
        return {};}
    const auto v=entries(now);const auto at=chosen(v);const auto all=pages();const auto p=size_t(std::find(all.begin(),all.end(),page_)-all.begin());
    switch(k){
        case Key::Back:close();return {};
        case Key::Left:case Key::PageUp:turn(all[(p+all.size()-1)%all.size()]);return {};
        case Key::Right:case Key::PageDown:turn(all[(p+1)%all.size()]);return {};
        case Key::Up:if(!v.empty())choose(v,at?at-1:v.size()-1);return {};
        case Key::Down:if(!v.empty())choose(v,at+1<v.size()?at+1:0);return {};
        case Key::Enter:return v.empty()?Act{}:offer(v[at],0,now);
        case Key::More:return v.empty()?Act{}:offer(v[at],1,now);
        case Key::Third:return v.empty()?Act{}:offer(v[at],2,now);}
    return {};}
Act Menu::click(size_t page,size_t row,size_t act,uint64_t now){
    if(!shown_)return {};
    if(act!=npos){if(ask_)return key(act?Key::Back:Key::Enter,now);const auto v=entries(now);return v.empty()?Act{}:offer(v[chosen(v)],act,now);}
    if(ask_){ask_.reset();return {};}   // beside the question: no
    const auto all=pages();if(page<all.size()){turn(all[page]);return {};}
    if(const auto v=entries(now);row<v.size())choose(v,row);
    return {};}
void Menu::answered(const Act& a,int status,const std::string& code,uint64_t moved,uint64_t now){
    using Is=Act::Is;if(a.is==Is::Seen||a.is==Is::None)return;
    if(status==200){
        if(a.is==Is::Fetch)say(!moved?"Nothing could be given back right now.":moved==1?"It is with you now.":num(int64_t(moved))+" things are with you now.",now,moved!=0);
        else if(a.is==Is::Aside)say("It waits for you again.",now,true);
        else if(a.is==Is::Undo)say("It waits for you now, on the page Cargo.",now,true);
        else if(a.is==Is::Answer)say(a.key=="yes"?"You agreed.":a.key=="no"?"You did not agree.":"The question is taken back.",now,true);
        else if(a.is==Is::Wish)say(!a.wish?"Nothing is decided now.":a.wish->say=="yes"?"You go along at your next start.":a.wish->say=="no"?"You stay on your own save.":"You are back on your own save at your next start.",now,true);
        else if(a.is==Is::Set){const auto s=std::find_if(settings_.begin(),settings_.end(),[&](const Setting& x){return x.key==a.key;});say(s==settings_.end()||s->later?"It counts from the next start on.":!world::menusettings::isSwitch(*s)?"It counts from now on.":a.value=="1"?"It is on now.":"It is off now.",now,true);}
        return;}
    if(a.is==Is::Wish||a.is==Is::Set){say("That could not be saved. Try again in a moment.",now);return;}
    say(status==0||(status>=500&&code!="full")?"The server does not answer. Try again in a moment.":code=="over"?"That has changed in the meantime.":code=="cargo-undo-off"?"The owner of this server does not allow that.":code=="found"?"Somebody has found it already.":code=="not-undoable"?"That cannot be taken back any more.":
        code=="not-yours"||code=="missing"?"It is not with you any more.":code=="not-fetched"?"Only what you fetched can be put back.":code=="caps"||code=="full"?"There is no more room for things that wait.":"The server does not allow that.",now);}
overlay::Menu Menu::picture(uint64_t now) const {
    overlay::Menu m;if(!shown_)return m;
    m.open=true;m.title=group_?"Your group":"OpenStrand";const auto w=group_?waits():0;if(w)m.under=w==1?"1 thing waits for you":num(int64_t(w))+" things wait for you";
    for(auto p:pages()){m.page=p==page_?m.pages.size():m.page;
        if(p==Page::Away)m.pages.push_back({"While you were away",icons::Clock,Sky,news()?news():recent().size(),news()!=0});
        else if(p==Page::Cargo)m.pages.push_back({"Cargo",icons::Crate,Gold,w,w!=0});
        else if(p==Page::Story){size_t n=0;for(auto& a:story_.asks)n+=a.mine=="can_answer";n+=(turn_.kind=="ahead"||turn_.kind=="moved")&&!(wish_&&wish_->say!="undo");m.pages.push_back({"Story",icons::Route,Good,n?n:story_.orders.size(),n!=0});}
        else if(p==Page::History)m.pages.push_back({"History",icons::Undo,Violet,0,false});
        else if(p==Page::Players){size_t n=people_.size();if(server_.online>0)n=std::max(n,size_t(server_.online-1));m.pages.push_back({"Players",icons::People,Sky,n,false});}
        else if(p==Page::Settings)m.pages.push_back({"Settings",icons::Gear,Grey,0,false});
        else{const size_t n=size_t(std::count_if(status_.parts.begin(),status_.parts.end(),[](const Part& x){return x.is==Part::Is::Broken;}));m.pages.push_back({"Mod status",icons::Shield,n?Bad:Good,n,n!=0});}}
    const auto v=entries(now);for(auto& e:v)m.rows.push_back(e.row);
    m.row=chosen(v);if(const auto f=first_.find(page_);f!=first_.end())m.first=f->second;
    m.first=overlay::MenuLayout::keep(m.rows,m.row,m.first,room_);
    if(ask_){m.detail=ask_->detail;m.detail.acts={{pad_?"A":"Enter",ask_->yes},{pad_?"B":"Esc","Leave it as it is"}};}
    else if(!v.empty()){const auto& e=v[m.row];m.detail=e.detail;for(size_t i=0;i<e.offers.size()&&i<3;++i)m.detail.acts.push_back({i==2?pad_?"Y":"Space":i?pad_?"X":"Del":pad_?"A":"Enter",e.offers[i].text,e.offers[i].why.empty()});}
    m.nothing=page_==Page::Players?"Nobody else is here right now.":page_==Page::Status?"":!known_?"Asking the server...":page_==Page::Away?"Nothing happened while you were away.":page_==Page::Cargo?"You have no cargo out there, and nothing waits for you.":page_==Page::Story?"No order is under way.":"Nothing has happened yet.";
    if(ask_)m.keys={{m.detail.acts[0].key,m.detail.acts[0].text},{m.detail.acts[1].key,m.detail.acts[1].text}};
    else if(pad_)m.keys={{"D-pad","Choose, and turn the page"},{"B","Close"}};
    else m.keys={{"\xE2\x86\x91 \xE2\x86\x93","Choose"},{"\xE2\x86\x90 \xE2\x86\x92","Turn the page"},{"Esc","Close"}};
    if(now<sayUntil_){m.say=say_;m.good=good_;}
    return m;}
overlay::Tidings Menu::tidings(uint64_t now) const {
    overlay::Tidings t;if(!cardAt_||cardDone_||now<cardAt_||now-cardAt_>=CardMs)return t;
    const auto v=away(now);if(v.empty())return t;
    t.on=true;t.title="While you were away";for(auto& e:v){if(t.rows.size()==CardRows)break;t.rows.push_back({e.row.text,e.row.sub,e.row.icon,e.row.tint});}
    t.key=key_;t.more=v.size()>CardRows?num(int64_t(v.size()-CardRows))+" more, and where your cargo is":"More about it, and where your cargo is";return t;}
}
