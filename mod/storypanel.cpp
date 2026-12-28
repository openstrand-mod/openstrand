#include "storypanel.h"
#include "hudtext.h"
#include <algorithm>
#include <map>
#include <set>
namespace mod::storypanel {
using hudtext::Line;
using json::Value;
namespace {
struct Doc {
    const Value& d;int64_t me=0;std::map<int64_t,std::string> names;
    explicit Doc(const Value& v):d(v){
        me=v.get("me").integer();
        for(auto& p:v.get("players").items())names[p.get("party").integer()]=p.get("name").string();}
    std::string name(int64_t party,bool mid=false) const {
        if(party&&party==me)return mid?"you":"You";
        auto it=names.find(party);return shortName(it==names.end()?std::string():it->second);}
    // "Bob", "Bob & Cy", "Bob, Cy & Dee", "Bob, Cy, Dee & 2 more": a sign every language reads (rowwords.h).
    std::string list(const std::vector<int64_t>& ps,size_t shown=3) const {
        std::string out;
        for(size_t i=0;i<ps.size()&&i<shown;++i){if(i)out+=(i+1==ps.size()&&ps.size()<=shown)?" & ":", ";out+=name(ps[i],true);}
        if(ps.size()>shown)out+=" & "+std::to_string(ps.size()-shown)+" more";
        return out;}
};
std::string num(int64_t n){return std::to_string(n);}
std::string plural(int64_t n,const char* one,const char* many){return num(n)+" "+(n==1?one:many);}
bool held(const std::string& where){return where=="porter"||where=="vehicle"||where=="cart"||where=="shelf";}
const Value& blockerOf(const Value& doc,const std::string& code,int64_t mission){
    for(auto& b:doc.get("blockers").items())if(b.get("code").string()==code&&b.get("mission").integer()==mission&&!b.get("mission").isNull())return b;
    static const Value none;return none;}
std::vector<int64_t> partiesOf(const Value& list){std::vector<int64_t> out;for(auto& p:list.items())out.push_back(p.integer());return out;}
std::string initialOf(const std::string& name){
    for(char c:name){if(c>='a'&&c<='z')return std::string(1,char(c-32));if((c>='A'&&c<='Z')||(c>='0'&&c<='9'))return std::string(1,c);}
    return "?";}
// "41 s" in the attention colour, or nothing when the deadline is unknown.
void seconds(Line& l,const Value& v){
#ifdef MUTANT_STORYPANEL_COUNTDOWN
    return;
#endif
    if(!v.isInt())return;
    l.text(", ").colour(Attention,num(v.integer())+" s");}
const char* kindName(const std::string& k){return k=="main"?"Main order":k=="sub"?"Side order":"Order";}
// The order as the game's own menus title it, "[Order No. 1] Smart Drug Delivery", when the mod read its number and name
// (ordernames.h); otherwise its kind. The name is cut at 40 characters (one row holds 150).
std::string titleOf(const Value& o,bool whole=false){
    const std::string name=o.get("name").isString()?o.get("name").string():std::string();
#ifndef MUTANT_STORYPANEL_TITLE
    if(!name.empty()){
        size_t chars=0,i=0;while(i<name.size()&&(whole||chars<40)){const unsigned char c=static_cast<unsigned char>(name[i]);i+=c<0x80?1:c<0xe0?2:c<0xf0?3:4;++chars;}
        const std::string cut=i<name.size()?name.substr(0,i)+"..":name;
        return o.get("number").isInt()&&o.get("number").integer()>0?"[Order No. "+std::to_string(o.get("number").integer())+"] "+cut:cut;}
#endif
    return kindName(o.get("kind").string());}

// The decisions of one kind for a mission.
const Value* decisionFor(const Value& doc,const std::string& type,int64_t mission){
    for(auto& x:doc.get("decisions").items())if(x.get("type").string()==type&&x.get("mission").integer()==mission)return &x;
    return nullptr;}

// A case's place in words.
std::string place(const Doc& D,const Value& c){
    const std::string where=c.get("where").string();const bool mine=c.get("mine").boolean();
    const std::string by=D.name(c.get("holder").integer());
#ifndef MUTANT_STORYPANEL_YOU
    if(where=="porter")return mine?"on your back":by+" carries it";
#else
    if(where=="porter")return by+" carries it";
#endif
    if(where=="vehicle")return mine?"in your vehicle":"in "+by+"'s vehicle";
    if(where=="cart")return mine?"on your cart":"on "+by+"'s cart";
    if(where=="shelf")return "stored by "+by;
    if(where=="ground")return "on the ground, free to take";
    if(where=="delivered")return c.get("delivered_by").isNull()?std::string("delivered"):"delivered by "+D.name(c.get("delivered_by").integer());
    if(where=="gone"||where=="lost")return "lost";
    return where.empty()?"not taken yet":where;}
// One case as a pip: a letter first, in brackets.
std::string pip(const Doc& D,const Value& c){
    const std::string where=c.get("where").string();
    if(where=="porter"||where=="vehicle"||where=="cart"){return c.get("mine").boolean()?"[Y]":"["+initialOf(D.name(c.get("holder").integer()))+"]";}
    if(where=="shelf")return "[s]";
    if(where=="ground")return "[g]";
    if(where=="delivered")return "[+]";
    if(where=="gone"||where=="lost")return "[x]";
    return "[ ]";}
// "You 2, Bob 1, on the ground 1, delivered 1".
std::string counts(const Doc& D,const Value& order){
    std::map<std::string,int> by;std::vector<std::string> sequence;int ground=0,delivered=0,lost=0,stored=0;
    for(auto& c:order.get("cases").items()){
        const std::string where=c.get("where").string();
        if(where=="porter"||where=="vehicle"||where=="cart"){const std::string n=D.name(c.get("holder").integer());if(!by.count(n))sequence.push_back(n);++by[n];}
        else if(where=="shelf")++stored;else if(where=="ground")++ground;else if(where=="delivered")++delivered;else ++lost;}
    // You first.
    std::stable_sort(sequence.begin(),sequence.end(),[](const std::string& a,const std::string& b){return (a=="You")>(b=="You");});
    std::string out;auto add=[&](const std::string& s){if(!out.empty())out+=", ";out+=s;};
    for(auto& n:sequence)add(n+" "+num(by[n]));
    if(stored)add("stored "+num(stored));
    if(ground)add("on the ground "+num(ground));
    if(delivered)add("delivered "+num(delivered));
    if(lost)add("lost "+num(lost));
    return out;}
int64_t missingCount(const Value& order){return int64_t(order.get("units").get("missing").items().size());}

// The one thing that matters most for this order now; false when there is none.
bool blockerLine(const Doc& D,const Value& order,Line& l){
    const Value& doc=D.d;const int64_t m=order.get("mission").integer();
    if(const Value* q=decisionFor(doc,"early_finish",m)){
        const std::string mine=q->get("mine").string();
        if(mine=="asker"){l.text("Asked to finish early: "+num(q->get("agreed").integer())+" of "+num(q->get("of").integer())+" agreed");seconds(l,q->get("deadline_s"));return true;}
        if(mine=="can_answer"){l.text(D.name(q->get("asker").integer())+" asks to finish early: hold F10 to agree");seconds(l,q->get("deadline_s"));return true;}
        if(mine=="answered"){l.text("You agreed to finish early, waiting for the others");seconds(l,q->get("deadline_s"));return true;}}
#ifndef MUTANT_STORYPANEL_PERMIT
    if(const Value* p=decisionFor(doc,"early_finish_permit",m)){
        l.text("The group agreed: confirm at the terminal again ").glyph(ConfirmGlyph);seconds(l,p->get("deadline_s"));return true;}
#endif
    const Value& wait=blockerOf(doc,"waiting_for_players",m);
    if(!wait.isNull()){
        const Value& d=wait.get("detail");const bool away=!blockerOf(doc,"not_at_destination",m).isNull();
        l.text(away?"Go to the destination: ":"Meet at the destination: ").colour(Attention,num(d.get("ready").integer())+" of "+num(d.get("of").integer())+" there");
        const auto others=partiesOf(d.get("players"));
        std::vector<int64_t> not_me;for(auto p:others)if(p!=D.me)not_me.push_back(p);
        if(!away&&!not_me.empty())l.text(", waiting for "+D.list(not_me));
        return true;}
    {const Value& rd=order.get("ready");
     if(order.get("finish").string()=="together"&&rd.get("of").integer()>=2&&rd.get("count").integer()==rd.get("of").integer()){
         l.colour(Attention,"Everyone is here").text(": hand in at the terminal ").glyph(ConfirmGlyph);return true;}}
    const Value& holds=blockerOf(doc,"other_porter_holds_case",m);
    const int64_t missing=missingCount(order);
    if(!holds.isNull()||missing>0){
        // Only what somebody still has to do something about: a case on the ground or not taken yet, and a lost one. A friend's cases are on
        // their way (the line above says who has them): "missing" sounded as if they were lost, with all three on a friend's back (live st54).
        std::set<int64_t> miss;for(auto& u:order.get("units").get("missing").items())miss.insert(u.integer());
        int64_t held=0,lost=0,ground=0;
        for(auto& c:order.get("cases").items())if(miss.count(c.get("unit").integer())){
            const std::string where=c.get("where").string();
            if(where=="porter"||where=="vehicle"||where=="cart")++held;else if(where=="gone"||where=="lost")++lost;else if(where=="ground")++ground;}
        if(!holds.isNull())held=std::max(held,int64_t(holds.get("detail").get("units").items().size()));
#ifndef MUTANT_STORYPANEL_PICKUP
        const int64_t left=std::max<int64_t>(0,missing-held-lost);
#else
        const int64_t left=missing;
#endif
        if(left)l.colour(Attention,"Still to pick up: "+plural(left,"case","cases"));
        if(left&&ground&&ground<left)l.text(", "+num(ground)+" on the ground");
        if(lost)l.text(left?", ":"").colour(Attention,"Lost: "+plural(lost,"case","cases"));
        if(left||lost)return true;}
    // A friend handed cases in: this player's own copies lie at the destination, and the terminal takes nothing before they are picked up.
    if(const auto n=int64_t(order.get("units").get("pick_up").items().size())){
#ifndef MUTANT_STORYPANEL_BY_ITSELF
        if(order.get("by_itself").boolean()){l.colour(Attention,"Handed in").text(": finished for you in a moment");return true;}
#endif
        l.colour(Attention,"Pick up at the destination: "+plural(n,"case","cases")).text(", then hand in");return true;}
    const Value& stale=blockerOf(doc,"stale_announcement",m);
    if(!stale.isNull()){l.text("No news from "+D.list(partiesOf(stale.get("detail").get("players")))+" for 30 s");return true;}
    return false;}

const char* finishWords(const std::string& v){return v=="each"?"finish alone":v=="together"?"meet at the destinations first":v=="host"?"the host hands in":v=="one"?"one hand-in for everyone":nullptr;}
const char* earlyWords(const std::string& v){return v=="allow"?"as the game allows":v=="ask"?"ask the group first (F10)":v=="all"?"every case is needed":nullptr;}
const char* cutsceneWords(const std::string& v){return v=="each"?"each skips alone":v=="majority"?"majority skips":v=="all"?"everyone must agree":v=="host"?"the host decides":nullptr;}
}

std::string orderTitle(const Value& order,bool whole){return titleOf(order,whole);}
std::string shortName(const std::string& name){
    if(name.empty())return "a friend";
    // 16 characters, counting UTF-8 code points.
    size_t chars=0,i=0;
    while(i<name.size()){
        if(chars==16)return name.substr(0,i)+"..";
        const unsigned char c=static_cast<unsigned char>(name[i]);i+=c<0x80?1:c<0xe0?2:c<0xf0?3:4;++chars;}
    return name;}

bool stripShown(const Facts& f){
#ifndef MUTANT_STORYPANEL_TRACKER
    if(f.tracker)return false;   // three orders with their to-dos reach y 430 (live st55)
#endif
#ifndef MUTANT_STORYPANEL_STRIP_HELD
    return f.inWorld&&!f.cutscene&&!f.loading&&!f.photoMode&&!f.dead&&!f.paused&&!f.held;
#else
    return f.inWorld&&!f.cutscene&&!f.loading&&!f.photoMode&&!f.dead&&!f.paused;
#endif
}
bool panelShown(const Facts& f){
#ifndef MUTANT_STORYPANEL_FACTS
#ifndef MUTANT_STORYPANEL_PAUSE
    if(f.paused)return false;   // drawn under the pause menu's backdrop, dimmed and sliced (live): in play only
#endif
    return f.held&&f.inWorld&&!f.cutscene&&!f.loading&&!f.photoMode&&!f.dead;
#else
    return f.held&&f.inWorld;
#endif
}

int pendingOrder(const Value& doc){
    const auto& orders=doc.get("orders").items();
    int best=-1;
    for(size_t i=0;i<orders.size();++i){
        const Value& o=orders[i];
        if(!o.get("here").boolean()||!o.get("shared").boolean())continue;
        const int64_t m=o.get("mission").integer();
        bool pending=missingCount(o)>0;
#ifndef MUTANT_STORYPANEL_PICK_UP_UNSAID
        // A friend handed it all in: nothing is missing, but this player's own copies still wait at the destination (live gs33: not a word).
        pending=pending||!o.get("units").get("pick_up").items().empty();
#endif
        for(auto& b:doc.get("blockers").items())if(!b.get("mission").isNull()&&b.get("mission").integer()==m){
            const std::string c=b.get("code").string();
            if(c=="missing_units"||c=="other_porter_holds_case"||c=="waiting_for_players"||c=="not_at_destination"||c=="decision_open"||c=="stale_announcement")pending=true;}
        if(!pending)continue;
        // A question open wins; otherwise the first.
        bool question=false;for(auto& x:doc.get("decisions").items())if(x.get("mission").integer()==m&&!x.get("mission").isNull())question=true;
#ifndef MUTANT_STORYPANEL_QUESTION
        if(question)return int(i);
#endif
        if(best<0)best=int(i);}
    return best;}

std::vector<std::u16string> stripRows(const Value& doc,int index,bool roomy){
    const auto& orders=doc.get("orders").items();
    if(index<0||size_t(index)>=orders.size())return {};
    const Value& o=orders[size_t(index)];const Doc D(doc);
    std::vector<std::u16string> out;const size_t width=roomy?Roomy:StripVisible;
    {Line l(width);
     const int64_t total=o.get("units").get("total").isInt()?o.get("units").get("total").integer():int64_t(o.get("cases").items().size());
     l.text(titleOf(o,roomy));
     const bool marks=roomy&&total<=12&&!o.get("cases").items().empty();   // the row under it shows a mark for each case, and how many are where
     if(!marks)l.text(": "+plural(total,"case","cases"));
     const int64_t done=int64_t(o.get("units").get("delivered_group").items().size());if(done&&!marks)l.text(", "+num(done)+" delivered");
     if(orders.size()>1){int n=0;for(auto& x:orders)if(x.get("here").boolean()&&x.get("shared").boolean())++n;if(n>1)l.text(" (1 of "+num(n)+" orders)");}
     out.push_back(l.str());}
    {Line l(width);const auto& cases=o.get("cases").items();
     if(cases.size()<=12){std::string pips;for(auto& c:cases)pips+=pip(D,c);l.text(pips);}
     const std::string c=counts(D,o);if(!c.empty())l.text(cases.size()<=12?"   "+c:c);
     if(!l.str().empty())out.push_back(l.str());}
    {Line l(width);if(blockerLine(D,o,l))out.push_back(l.str());}
    if(out.size()>StripRows)out.resize(StripRows);
    return out;}

std::vector<std::u16string> panelRows(const Value& doc){
    const Doc D(doc);std::vector<std::u16string> out;
    auto row=[&](Line& l){if(!l.str().empty())out.push_back(l.str());};
    auto text=[&](const std::string& s){Line l(PanelVisible);l.text(s);row(l);};
    {Line l(PanelVisible);l.text("GROUP STORY");
     if(doc.get("source").string()=="replay")l.text(" (replay)");
     const std::string me=D.names.count(D.me)?D.names.at(D.me):std::string();if(!me.empty())l.text(", "+shortName(me));
     row(l);}
    const auto& health=doc.get("health");
    if(!health.get("server_ok").boolean(true)){Line l(PanelVisible);l.colour(Attention,"Server not reachable").text(": what this game knows");row(l);}
    if(health.get("loading").boolean())text("The game is loading.");
    if(health.get("announcements_refused").boolean()||health.get("finish_refused").boolean())text("This server is older: some story steps are not shared.");
    for(auto& x:doc.get("decisions").items())if(x.get("type").string()=="host_save")text("The host is saving the group's checkpoint.");
    // The orders, the nearest to finishing (fewest missing) first, at most two.
    std::vector<const Value*> orders;
    for(auto& o:doc.get("orders").items())if(o.get("here").boolean()&&o.get("shared").boolean())orders.push_back(&o);
#ifndef MUTANT_STORYPANEL_ORDER
    std::stable_sort(orders.begin(),orders.end(),[](const Value* a,const Value* b){return missingCount(*a)<missingCount(*b);});
#endif
    if(orders.size()>2)orders.resize(2);
    if(orders.empty()){
        // Friends on the same order of one case each have a case of their own: "not shared" sounded as if they were not on it together.
        size_t mine=0,single=0;for(auto& o:doc.get("orders").items())if(o.get("here").boolean()){++mine;if(o.get("units").get("total").integer()==1)++single;}
#ifndef MUTANT_STORYPANEL_SINGLE
        if(mine&&single==mine){text("Your orders have one case each: nothing to share out.");text("The group menu shows all orders under way.");}
        else
#endif
        {text("No shared story order.");
        text("Friends on the same order as you share its cases.");}}
    for(size_t k=0;k<orders.size();++k){
        const Value& o=*orders[k];const int64_t m=o.get("mission").integer();
        {Line l(PanelVisible);const bool named=o.get("name").isString()&&!o.get("name").string().empty();
         l.text(titleOf(o)+(orders.size()>1&&!named?" "+num(int64_t(k+1)):std::string()));
         const auto& dest=o.get("destination");
         l.text(dest.get("multiple").boolean()?", several destinations":dest.get("known").boolean()?", destination known":", destination not known");
         const int64_t total=o.get("units").get("total").isInt()?o.get("units").get("total").integer():int64_t(o.get("cases").items().size());
         l.text(", "+plural(total,"case","cases"));row(l);}
        // Cases: a row each up to eight.
        const auto& cases=o.get("cases").items();size_t n=0;
        for(auto& c:cases){
            if(n==8){text("  and "+num(int64_t(cases.size()-8))+" more cases");break;}
            Line l(PanelVisible);l.text("  "+pip(D,c)+" Case "+num(c.get("unit").integer()+1)+": "+place(D,c));row(l);++n;}
        if(cases.empty()&&o.get("units").get("total").integer()>0)text("  Where the cases are is not known yet.");
        // Players on the order.
        const auto& ps=o.get("participants").items();
        if(!ps.empty()){text("  Players on this order:");size_t shown=0;
            for(auto& p:ps){
                if(shown==6){text("    and "+num(int64_t(ps.size()-6))+" more");break;}
                const int64_t party=p.get("party").integer();
                Line l(PanelVisible);l.text("    "+std::string(p.get("you").boolean()?"You":D.name(party))+": ");
                int held_n=0;for(auto& c:cases)if(held(c.get("where").string())&&c.get("holder").integer()==party&&!c.get("holder").isNull())++held_n;
                const bool ready=p.get("status").string()=="ready";
                l.text(ready?"at the destination (ready)":"under way");
                if(held_n)l.text(", carries "+plural(held_n,"case","cases"));
                if(p.get("stale").boolean())l.colour(Attention," (no news)");
                row(l);++shown;}}
        // Open question for this order.
        if(const Value* q=decisionFor(doc,"early_finish",m)){
            Line l(PanelVisible);const std::string mine=q->get("mine").string();
            l.text(q->get("mine").string()=="asker"?std::string("  You asked to finish early"):"  "+D.name(q->get("asker").integer())+" asks to finish early");seconds(l,q->get("deadline_s"));row(l);
            std::vector<int64_t> yes,wait;for(auto& v:q->get("votes").items())(v.get("answer").string()=="yes"?yes:wait).push_back(v.get("party").integer());
            Line w(PanelVisible);w.text("    agreed: "+(yes.empty()?std::string("nobody yet"):D.list(yes)));if(!wait.empty())w.text("; waiting for "+D.list(wait));row(w);
            if(mine=="can_answer")text("    You can agree: hold F10 for one second.");}
        if(const Value* p=decisionFor(doc,"early_finish_permit",m)){
            Line l(PanelVisible);l.text("  The group agreed: confirm at the terminal again ").glyph(ConfirmGlyph);seconds(l,p->get("deadline_s"));row(l);}
        // What blocks the finish.
        if(!decisionFor(doc,"early_finish",m)&&!decisionFor(doc,"early_finish_permit",m)){
            Line l(PanelVisible);l.text("  Now: ");const size_t before=l.str().size();
            if(blockerLine(D,o,l)&&l.str().size()>before)out.push_back(l.str());}
    }
    // Rules in force.
    {const auto& r=doc.get("rules");
     if(r.get("known").boolean()||!r.get("story_finish").string().empty()){
         const char* f=finishWords(r.get("story_finish").string());const char* e=earlyWords(r.get("story_early_finish").string());const char* c=cutsceneWords(r.get("cutscene_skip").string());
         text("Rules for finishing: "+std::string(f?f:r.get("story_finish").string().c_str())+".");
         text("  Early finish: "+std::string(e?e:r.get("story_early_finish").string().c_str())+". Cutscene skip: "+std::string(c?c:r.get("cutscene_skip").string().c_str())+".");
         if(r.get("story_cases").string()=="off")text("  Story cases are not shared in this game.");}}
    // What the group can do.
    {std::vector<Line> options;
     for(auto& x:doc.get("options").items()){
         const std::string id=x.get("id").string();const bool on=x.get("enabled").boolean();
         if(id=="skip_cutscene_vote"||id=="skip_alone")continue;     // a shown panel means no cutscene
#ifndef MUTANT_STORYPANEL_OPTIONS
         if(!x.get("mission").isNull()){bool listed=false;for(auto* o:orders)if(o->get("mission").integer()==x.get("mission").integer())listed=true;if(!listed)continue;}
#endif
         if(!on&&x.get("why").string()!="asking"&&x.get("why").string()!="server_unreachable")continue;
         Line l(PanelVisible);l.text("  ");
         if(id=="answer_yes")l.text("Agree to finish early: hold F10 for one second");
         else if(id=="confirm_again")l.text("Confirm at the terminal again ").glyph(ConfirmGlyph);
         else if(id=="go_to_destination")l.text("Go to the destination");
         else if(id=="wait_for_ready")l.text("Wait for the others at the destination");
         else if(id=="finish_now"){l.text("Hand in at the terminal ").glyph(ConfirmGlyph);if(x.get("missing").isInt()&&x.get("missing").integer()>0)l.text(" ("+plural(x.get("missing").integer(),"case","cases")+" missing)");}
         else if(id=="finish_early_ask"){l.text("Ask the group to finish early: confirm at the terminal ").glyph(ConfirmGlyph);
             if(!on)l.text(x.get("why").string()=="asking"?" (already asked)":" (server not reachable)");}
         else if(id=="partial_delivery"){l.text("Hand in what you carry ").glyph(ConfirmGlyph);l.text(" (partial delivery)");}
         else l.text(id);
         if(x.get("expires_s").isInt())seconds(l,x.get("expires_s"));
         options.push_back(l);}
     if(!options.empty()){text("You can:");for(auto& l:options)out.push_back(l.str());}}
    if(out.size()>PanelRows){
        const size_t cut=out.size()-(PanelRows-1);out.resize(PanelRows-1);
        Line l(PanelVisible);l.text("  and "+num(int64_t(cut))+" more lines");out.push_back(l.str());}
    return out;}

Rows rows(const Value& doc,const Facts& f){
    Rows r;
    if(panelShown(f))r.panel=panelRows(doc);
#ifndef MUTANT_STORYPANEL_ROOMY
    if(stripShown(f)){const int i=pendingOrder(doc);if(i>=0)r.strip=stripRows(doc,i,f.roomy);}
#else
    if(stripShown(f)){const int i=pendingOrder(doc);if(i>=0)r.strip=stripRows(doc,i);}
#endif
    return r;}
}
