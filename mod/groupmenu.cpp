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
void put(Thing& t,const std::array<double,3>& at,const std::array<double,3>& me){t.at=overlay::Vec3{at[0],at[2],at[1]};t.metres=std::hypot(at[0]-me[0],at[2]-me[2]);}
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
std::set<int64_t> Menu::orders() const {std::set<int64_t> s;for(auto& l:journal_.lines){if(l.order)s.insert(l.order);s.insert(l.orders.begin(),l.orders.end());}return s;}
size_t Menu::news() const {size_t n=0;for(auto* l:recent())n+=l->id>told_;return n;}
size_t Menu::waits() const {size_t n=0;for(auto& b:journal_.waiting)n+=b.items.size();return n;}
std::vector<Menu::Page> Menu::pages() const {std::vector<Page> v{Page::Away,Page::Cargo,Page::History};if(!settings_.empty())v.push_back(Page::Settings);return v;}
void Menu::open(){
    shown_=true;ask_.reset();cardDone_=true;sayUntil_=0;
    // On what is new; else on what waits for him.
    if(news())turn(Page::Away);else if(page_==Page::Away&&recent().empty())turn(Page::Cargo);
}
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
std::vector<Menu::Entry> Menu::history(uint64_t now) const {
    std::vector<Entry> out;std::string last;for(auto& l:journal_.lines){out.push_back(entry(l,now));const std::string h=when(std::max<int64_t>(0,int64_t(now/1000)-l.at));if(h!=last)out.back().row.head=last=h;out.back().row.fresh=false;}
    return out;}
// What fetching these would do, from what the server says about them.
Menu::Offer Menu::fetch(const std::vector<std::pair<const Batch*,const Item*>>& v,bool all) const {
    Offer o;o.text=all?"Fetch everything":"Fetch it";o.act.is=Act::Is::Fetch;size_t back=0,place=0,locker=0;double kg=0;bool weighed=bool(names_.weight);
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
        {Thing::Is::Other,"With others",icons::People,Gold,"They can hand it in, or give it back to you."},{Thing::Is::Ground,"Lying out there",icons::Pin,Gold,"Anybody can pick it up."},{Thing::Is::Mule,"Taken by MULEs",icons::Mule,Bad,"MULEs bring what they take to their camp. You can get it back there."}};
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
            if((t.is==Thing::Is::With||t.is==Thing::Is::Vehicle||t.is==Thing::Is::Locker)&&!back.ids.empty()&&t.is!=Thing::Is::Vehicle){Offer o;o.text="Put it back";o.act=back;overlay::Menu::Detail q;q.ask=true;q.title="Put it back?";q.icon=icons::Undo;q.tint=Sky;q.text="It waits for you again, as before you fetched it.";
                q.facts={{"What",times(item(t.hash,t.amount),int64_t(back.ids.size()))}};q.points={"It leaves your back at once.","You can fetch it again whenever you like."};if(t.is==Thing::Is::Locker)q.points[0]="It leaves your locker at once.";
                o.ask=std::move(q);e.offers.push_back(std::move(o));}
            if(t.at&&(t.is==Thing::Is::Ground||t.is==Thing::Is::Other||t.is==Thing::Is::Mule)){Offer o;const bool on=!t.id.empty()&&t.id==way_;o.text=on?"Stop showing the way":"Show me the way";o.act.is=on?Act::Is::NoWay:Act::Is::Way;o.act.ids={t.id};o.act.at=t.at;o.act.name=e.row.text;e.offers.push_back(std::move(o));}
            out.push_back(std::move(e));}}
    // What can still be taken back.
    bool first=true;for(auto& l:journal_.lines)if(l.undo>0){Entry e=entry(l,now);e.id="u"+e.id;e.row.fresh=false;if(std::exchange(first,false))e.row.head="Used up or lost";out.push_back(std::move(e));}
    return out;}
std::vector<Menu::Entry> Menu::switches() const {
    std::vector<Entry> out;for(auto& s:settings_){Entry e;e.id=s.key;e.row.text=s.name;e.row.icon=icons::Gear;e.row.tint=s.on?Good:Grey;e.row.on=s.on;if(s.later)e.row.sub="From the next start on";
        e.detail={s.name,s.text,icons::Gear,s.on?Good:Grey,{{"Now",s.on?"On":"Off"}},{},false,{}};Offer o;o.text=s.on?"Switch it off":"Switch it on";o.act.is=Act::Is::Set;o.act.key=s.key;o.act.on=!s.on;e.offers.push_back(std::move(o));out.push_back(std::move(e));}
    return out;}
std::vector<Menu::Entry> Menu::entries(uint64_t now) const {return page_==Page::Away?away(now):page_==Page::Cargo?cargo(now):page_==Page::History?history(now):switches();}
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
    if(o.ask){ask_=Ask{o.act,*o.ask};return {};}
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
        case Key::More:return v.empty()?Act{}:offer(v[at],1,now);}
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
        else if(a.is==Is::Set){const auto s=std::find_if(settings_.begin(),settings_.end(),[&](const Setting& x){return x.key==a.key;});say(s!=settings_.end()&&s->later?"It counts from the next start on.":a.on?"It is on now.":"It is off now.",now,true);}
        return;}
    say(status==0||(status>=500&&code!="full")?"The server does not answer. Try again in a moment.":code=="cargo-undo-off"?"The owner of this server does not allow that.":code=="found"?"Somebody has found it already.":code=="not-undoable"?"That cannot be taken back any more.":
        code=="not-yours"||code=="missing"?"It is not with you any more.":code=="not-fetched"?"Only what you fetched can be put back.":code=="caps"||code=="full"?"There is no more room for things that wait.":"The server does not allow that.",now);}
overlay::Menu Menu::picture(uint64_t now) const {
    overlay::Menu m;if(!shown_)return m;
    m.open=true;m.title="Your group";const auto w=waits();if(w)m.under=w==1?"1 thing waits for you":num(int64_t(w))+" things wait for you";
    for(auto p:pages()){m.page=p==page_?m.pages.size():m.page;
        if(p==Page::Away)m.pages.push_back({"While you were away",icons::Clock,Sky,news()?news():recent().size(),news()!=0});
        else if(p==Page::Cargo)m.pages.push_back({"Cargo",icons::Crate,Gold,w,w!=0});
        else if(p==Page::History)m.pages.push_back({"History",icons::Undo,Violet,0,false});
        else m.pages.push_back({"Settings",icons::Gear,Grey,0,false});}
    const auto v=entries(now);for(auto& e:v)m.rows.push_back(e.row);
    m.row=chosen(v);if(const auto f=first_.find(page_);f!=first_.end())m.first=f->second;
    m.first=overlay::MenuLayout::keep(m.rows,m.row,m.first,room_);
    if(ask_){m.detail=ask_->detail;m.detail.acts={{pad_?"A":"Enter",ask_->act.is==Act::Is::Fetch?"Fetch":ask_->act.is==Act::Is::Aside?"Put it back":"Take it back"},{pad_?"B":"Esc","Leave it as it is"}};}
    else if(!v.empty()){const auto& e=v[m.row];m.detail=e.detail;for(size_t i=0;i<e.offers.size()&&i<2;++i)m.detail.acts.push_back({i?pad_?"X":"Del":pad_?"A":"Enter",e.offers[i].text,e.offers[i].why.empty()});}
    m.nothing=!known_?"Asking the server...":page_==Page::Away?"Nothing happened while you were away.":page_==Page::Cargo?"You have no cargo out there, and nothing waits for you.":"Nothing has happened yet.";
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
