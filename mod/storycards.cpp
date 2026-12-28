#include "storycards.h"
#include "hudtext.h"
#include "../world/storycases.h"
#include <cmath>
#include <map>
#include <set>
namespace mod::storycards {
using hudtext::Line;
using json::Value;
using storypanel::Attention;
using storypanel::ConfirmGlyph;
using storypanel::shortName;
namespace {
struct Names {
    int64_t me=0;std::map<int64_t,std::string> byParty;int64_t host=0;
    explicit Names(const Value& d){
        me=d.get("me").integer();
        for(auto& p:d.get("players").items()){const int64_t k=p.get("party").integer();byParty[k]=p.get("name").string();if(p.get("host").boolean())host=k;}}
    std::string of(int64_t party,bool mid=false) const {
        if(party&&party==me)return mid?"you":"You";
        auto it=byParty.find(party);return shortName(it==byParty.end()?std::string():it->second);}
    std::string list(const std::vector<int64_t>& ps,size_t shown=3) const {
        std::string out;
        for(size_t i=0;i<ps.size()&&i<shown;++i){if(i)out+=(i+1==ps.size()&&ps.size()<=shown)?" & ":", ";out+=of(ps[i],true);}
        if(ps.size()>shown)out+=" & "+std::to_string(ps.size()-shown)+" more";
        return out;}
};
std::string num(int64_t n){return std::to_string(n);}
bool held(const std::string& where){return where=="porter"||where=="vehicle"||where=="cart"||where=="shelf";}
// "case 3", "cases 1, 2, 5", "cases 1, 2, 3, 4 ..": case numbers are the units plus one, as the panel shows them.
std::string caseNumbers(const std::vector<int64_t>& units){
    std::string out=units.size()==1?"case ":"cases ";
    for(size_t i=0;i<units.size()&&i<4;++i)out+=(i?", ":"")+num(units[i]+1);
    if(units.size()>4)out+=" ..";
    return out;}
const Value* decision(const Value& doc,const std::string& type,int64_t mission,bool anyMission=false){
    for(auto& x:doc.get("decisions").items())if(x.get("type").string()==type&&(anyMission||x.get("mission").integer()==mission))return &x;
    return nullptr;}
// The others who have the order; with none of them the terminal's own page says everything there is to say.
std::vector<int64_t> othersOf(const Value& order){std::vector<int64_t> out;for(auto& p:order.get("participants").items())if(!p.get("you").boolean()&&p.get("party").isInt())out.push_back(p.get("party").integer());return out;}
bool onlyMine(const Value& order){
#ifndef MUTANT_STORYCARDS_ALONE
    return !order.get("shared").boolean()||othersOf(order).empty();
#else
    (void)order;return false;
#endif
}
void put(Rows& out,const Line& l){if(!l.str().empty())out.push_back(l.str());}
}

bool handCardShown(const storypanel::Facts& f){
#ifndef MUTANT_STORYCARDS_SHOWN
    if(!f.terminal)return false;
#endif
#ifdef MUTANT_STORYCARDS_EVENT
    if(f.cutscene)return false;   // live cd3: the game's event test is true at the terminal's menu, so the card never came
#endif
#ifndef MUTANT_STORYCARDS_EVERY_PAGE
    if(!f.handPage)return false;   // the other pages of the terminal are full: live st54, the card stood over their text
#endif
#ifndef MUTANT_STORYCARDS_BOX
    if(f.box)return false;   // live gs31: the locker's tutorial and the card were written over each other
#endif
    return f.cardTerminal&&f.inWorld&&!f.loading&&!f.photoMode&&!f.dead&&!f.paused;}
bool voteCardShown(const storypanel::Facts& f){
#ifndef MUTANT_STORYCARDS_SWITCH
    if(!f.cardCutscene)return false;
#endif
    return f.voteScene&&f.inWorld&&!f.loading&&!f.photoMode&&!f.dead&&!f.paused;}

bool elsewhere(const std::array<double,3>& a,const std::array<double,3>& b){
    const double d=std::hypot(std::hypot(a[0]-b[0],a[1]-b[1]),a[2]-b[2]);
    return std::isfinite(d)&&d>HandInRange;}
int handOrder(const Value& doc,const std::set<int64_t>& far_){
    const int pending=storypanel::pendingOrder(doc);
#ifndef MUTANT_STORYCARDS_ORDER
    const auto& orders=doc.get("orders").items();
#ifndef MUTANT_STORYCARDS_ELSEWHERE
    const auto away=[&](size_t i){return far_.count(orders[i].get("mission").integer())!=0;};
#else
    const auto away=[&](size_t){(void)far_;return false;};
#endif
    if(pending>=0&&size_t(pending)<orders.size()&&!away(size_t(pending)))return pending;
    for(size_t i=0;i<orders.size();++i)if(orders[i].get("here").boolean()&&orders[i].get("shared").boolean()&&!away(i))return int(i);
    return -1;
#else
    return pending;
#endif
}
std::string handWhy(const Value& doc,const storypanel::Facts& f){
    if(!f.cardTerminal)return "switch-off";
    if(!f.terminal)return "no-terminal";
    if(!f.inWorld)return "not-in-world";
    if(f.loading)return "loading";
    if(f.paused)return "paused";
    if(f.dead)return "dead";
    if(f.photoMode)return "photo-mode";
    if(!f.handPage)return "other-page";
    if(f.box)return "box-open";
    const int order=handOrder(doc,f.elsewhere);
    if(order<0)return handOrder(doc)<0?"no-shared-order":"handed-in-elsewhere";
    if(onlyMine(doc.get("orders").items()[size_t(order)]))return "only-you";
    return handCardShown(f)?"":"hidden";
}
std::string voteWhy(const Value& doc,const storypanel::Facts& f){
    if(!f.cardCutscene)return "switch-off";
    if(!f.voteScene)return "no-vote";
    if(!f.inWorld)return "not-in-world";
    if(f.loading)return "loading";
    if(f.paused)return "paused";
    if(f.dead)return "dead";
    if(f.photoMode)return "photo-mode";
    if(f.voteDecidedMs<0&&!decision(doc,"cutscene_skip",0,true))return "no-vote-in-document";
    return voteCardShown(f)?"":"hidden";
}

Rows handCardRows(const Value& doc,int index,bool roomy,bool partial,bool handing){
    const auto& orders=doc.get("orders").items();
    if(index<0||size_t(index)>=orders.size())return {};
    const Value& o=orders[size_t(index)];const Names N(doc);const int64_t mission=o.get("mission").integer();
    const auto& cases=o.get("cases").items();
    if(onlyMine(o))return {};
    Rows out;const size_t width=roomy?storypanel::Roomy:CardVisible;
    {Line l(width);l.text("HAND-IN: "+storypanel::orderTitle(o,roomy));put(out,l);}
    // What a friend handed in lies here once more for this player (the game wants the cases from him too): on his back already, or still to be picked up.
    const Value& all_=o.get("units");std::set<int64_t> pick,here;
#ifndef MUTANT_STORYCARDS_PICK_UP
    for(auto& u:all_.get("pick_up").items())pick.insert(u.integer());
#endif
    for(auto& u:all_.get("delivered_here").items())here.insert(u.integer());
    // On your back: the cases this porter carries.
    {std::vector<int64_t> mine;for(auto& c:cases){const int64_t u=c.get("unit").integer();
         const bool copy=!all_.get("pick_up").isNull()&&c.get("where").string()=="delivered"&&!pick.count(u)&&!here.count(u);
         if(c.get("mine").boolean()||copy)mine.push_back(u);}
     Line l(width);l.text("On your back: "+num(int64_t(mine.size())));if(!mine.empty())l.text(" ("+caseNumbers(mine)+")");put(out,l);}
    // Delivered by friends, with whom.
    {std::vector<std::pair<std::string,std::vector<int64_t>>> by;std::vector<int64_t> units;   // by whom, in order: "cases 1, 2 by Cy, case 4 by Bob"
     for(auto& c:cases){
#ifndef MUTANT_STORYCARDS_FRIENDS
        if(c.get("where").string()!="delivered"||c.get("delivered_by").isNull()||c.get("delivered_by").integer()==N.me)continue;
#else
        if(c.get("where").string()!="delivered")continue;
#endif
        const int64_t unit=c.get("unit").integer();const auto who=N.of(c.get("delivered_by").integer());units.push_back(unit);
        bool found=false;for(auto& g:by)if(g.first==who){g.second.push_back(unit);found=true;}
        if(!found)by.push_back({who,{unit}});}
     if(!units.empty()){Line l(width);l.text("Friends delivered: "+num(int64_t(units.size())));
     if(!pick.empty()){l.text(", ").colour(Attention,"yours lie here: "+caseNumbers({pick.begin(),pick.end()}));}
     else if(by.size()>1||by[0].first!=N.of(-1)){std::string t;for(size_t i=0;i<by.size()&&i<3;++i)t+=(i?", ":"")+caseNumbers(by[i].second)+" by "+by[i].first;if(by.size()>3)t+=" ..";l.text(" ("+t+")");}   // a friend who is not here has no name: the count says it all
     put(out,l);}}
    // Missing, and where each one is.
    int64_t missing=int64_t(o.get("units").get("missing").items().size());
    {std::string where;std::vector<std::pair<std::string,std::vector<int64_t>>> groups;   // by place, in order: "cases 1, 2, 3 Bob, case 4 ground"
     for(auto& u:o.get("units").get("missing").items()){
         std::string at="?";
         for(auto& c:cases)if(c.get("unit").integer()==u.integer()){
             const std::string w=c.get("where").string();
             at=held(w)?(w=="shelf"?"stored by ":"")+N.of(c.get("holder").integer()):w=="ground"?"ground":w=="gone"||w=="lost"?"lost":"?";}
         bool found=false;for(auto& g:groups)if(g.first==at){g.second.push_back(u.integer());found=true;}
         if(!found)groups.push_back({at,{u.integer()}});}
     size_t n=0;for(auto& g:groups){if(n++==3){where+=" ..";break;}where+=(n>1?", ":"")+caseNumbers(g.second)+" "+g.first;}
     Line l(width);
     if(missing)l.colour(Attention,"Missing: "+num(missing));else l.text("Missing: 0");
     if(cases.empty()&&missing)l.text(" (where they are is not known yet)");
     else if(!where.empty())l.text(" ("+where+")");
     put(out,l);}
    // What Confirm does under the group's rule.
    const std::string early=doc.get("rules").get("story_early_finish").string();
    const std::vector<int64_t> others=othersOf(o);
    const Value* asked=decision(doc,"early_finish",mission);const Value* permit=decision(doc,"early_finish_permit",mission);
#ifndef MUTANT_STORYCARDS_RULE
    const bool allow=early=="allow"||early.empty();
#else
    const bool allow=true;
#endif
    const bool all=early=="all"&&missing>0;
#ifndef MUTANT_STORYCARDS_PARTIAL
    if(partial&&missing>0){   // the game takes them as a part (live gs100: the card promised a question that never came)
        Line l(width);l.text("Confirm ").glyph(ConfirmGlyph);l.text(" hands in what you carry.");put(out,l);
        Line m(width);m.text("The order stays open for the other cases.");put(out,m);
        if(out.size()>HandRows)out.resize(HandRows);
        return out;}
#endif
#ifndef MUTANT_STORYCARDS_EARLY_WORD
    if(!handing&&missing>0&&!permit&&!all&&!(asked&&asked->get("mine").string()=="asker"))return out;   // the first page: the terminal has not said yet whether the order can be finished
#endif
    {Line l(width);l.text(pick.empty()||missing?"Confirm ":"Pick them up, then confirm ").glyph(ConfirmGlyph);
     if(missing==0&&!pick.empty())l.text("");
     else if(missing==0)l.text(" hands in everything: nothing is missing.");
     else if(permit)l.text(" finishes: the group agreed.");
     else if(asked&&asked->get("mine").string()=="asker")l.text(" waits: you asked the group.");
     else if(allow)l.text(" finishes for you; friends keep theirs.");
     else if(all)l.text(" will not finish: every case is needed.");
     else l.text(" asks "+N.list(others)+" ("+num(world::storycases::AskSeconds)+" s).");
     put(out,l);
     Line m(width);
     if(missing==0||permit||allow||(asked&&asked->get("mine").string()=="asker")){
         if(permit&&permit->get("deadline_s").isInt())m.text("Confirm again within "+num(permit->get("deadline_s").integer())+" s.");
         else if(asked&&asked->get("mine").string()=="asker"&&asked->get("deadline_s").isInt())m.text(num(asked->get("agreed").integer())+" of "+num(asked->get("of").integer())+" agreed, "+num(asked->get("deadline_s").integer())+" s left.");}
     else if(all)m.text("Partial delivery is possible: hand in what you carry.");
     else m.text("Then confirm again.");
     put(out,m);}
    if(out.size()>HandRows)out.resize(HandRows);
    return out;}

Rows voteCardRows(const Value& doc,const storypanel::Facts& f){
    // Decided: one line, for a moment (this game's own fact, not the document's, which is up to a second old).
#ifndef MUTANT_STORYCARDS_DECIDED
    if(f.voteDecidedMs>=0){
        Rows out;if(f.voteDecidedMs<=DecidedMs){Line l(CardVisible);l.colour(Attention,"Skipping for everyone");out.push_back(l.str());}
        return out;}
#endif
    const Value* d=decision(doc,"cutscene_skip",0,true);
    if(!d||d->get("decided").boolean())return {};
    const Names N(doc);Rows out;
    const bool host=d->get("rule").string()=="host"&&d->get("host_in").boolean();
    const int64_t votes=d->get("votes").integer(),total=d->get("total").integer(),need=d->get("required").integer();
    std::vector<int64_t> voters;for(auto& v:d->get("voters").items())voters.push_back(v.integer());
    {Line l(CardVisible);l.colour(Attention,"SKIP?").text("  ");
     if(host){l.text(N.host==0?"The host decides":N.host==N.me?"You decide, as the host":"The host decides ("+N.of(N.host)+")");}
     else{
#ifndef MUTANT_STORYCARDS_NEEDED
         l.text(num(votes)+" of "+num(total)+" voted . "+num(need)+" needed");
#else
         l.text(num(votes)+" of "+num(total)+" voted . "+num(total)+" needed");
#endif
         if(d->get("rule").string()=="host")l.text(" . the host is not here");
         if(d->get("deadline_s").isInt())l.text(" . ").colour(Attention,num(d->get("deadline_s").integer())+" s");}
     put(out,l);}
    {Line l(CardVisible);l.text(voters.empty()?"Voted: nobody yet":"Voted: "+N.list(voters));
     if(!host&&total>votes){l.text(" . "+num(total-votes)+" waiting");}
     put(out,l);}
    {Line l(CardVisible);
     if(host&&N.host==N.me)l.text("Skip button = skip for everyone . Hold F10 3 s = alone");
     else if(host)l.text("Hold F10 3 s = skip just for you");
     else if(d->get("mine").string()=="voted")l.text("You voted . Hold F10 3 s = skip just for you");
     else l.text("Skip button = vote . Hold F10 3 s = skip just for you");
     put(out,l);}
    if(out.size()>VoteRows)out.resize(VoteRows);
    return out;}

Cards cards(const Value& doc,const storypanel::Facts& f){
    Cards c;
    if(handCardShown(f)){const int i=handOrder(doc,f.elsewhere);if(i>=0)c.hand=handCardRows(doc,i,f.roomy,f.partial.count(doc.get("orders").items()[size_t(i)].get("mission").integer())!=0,f.handing);}
    if(voteCardShown(f))c.vote=voteCardRows(doc,f);
    return c;}
}
