// The hand-in card and the cutscene vote card (storycards.h) from the golden group story states (world/testdata/storystate): what each
// card says in each scenario, when each is drawn (terminal menu, pause, load, death, the two switches), the names typed by players, the
// width of every row. STORYCARDS_PRINT=1 prints the rows of each scenario. One mutant per protection (Makefile STORYCARDS_MUTANTS).
#include "storycards.h"
#include "hudtext.h"
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <sstream>
#include "../common/test_support.h"
using namespace mod::storycards;
using mod::storypanel::Facts;
namespace storypanel=mod::storypanel;
namespace {
std::string folder(){std::string f=__FILE__;auto slash=f.find_last_of('/');return (slash==std::string::npos?std::string("."):f.substr(0,slash))+"/../world/testdata/storystate/";}
json::Value golden(const std::string& name){std::ifstream f(folder()+name+".json");std::stringstream b;b<<f.rdbuf();if(b.str().empty()){std::fprintf(stderr,"missing golden %s\n",name.c_str());++failures;return {};}return json::parse(b.str());}
std::u16string u(const std::string& s){std::u16string o;for(char c:s)o+=char16_t(static_cast<unsigned char>(c));return o;}
bool has(const Rows& rows,const std::string& part){for(auto& r:rows)if(r.find(u(part))!=std::u16string::npos)return true;return false;}
bool is(const Rows& rows,size_t i,const std::string& part){return i<rows.size()&&rows[i].find(u(part))!=std::u16string::npos;}
size_t seen(const std::u16string& r){size_t n=0;bool tag=false;for(size_t i=0;i<r.size();++i){if(r[i]==u'<'){tag=true;if(r.compare(i,12,u"<ds-ficon na")==0)n+=2;continue;}if(tag){if(r[i]==u'>')tag=false;continue;}if(r.compare(i,4,u"&lt;")==0)i+=3;++n;}return n;}
std::string plain(const std::u16string& r){std::string o;bool tag=false;for(char16_t c:r){if(c==u'<')tag=true;else if(c==u'>'&&tag){tag=false;}else if(!tag)o+=char(c);}return o;}
Rows hand(const std::string& name){auto d=golden(name);return handCardRows(d,handOrder(d));}
Rows vote(const std::string& name,Facts f=Facts()){f.voteScene=true;f.inWorld=true;return voteCardRows(golden(name),f);}
void print(const char* title,const Rows& r){if(!std::getenv("STORYCARDS_PRINT"))return;std::printf("-- %s\n",title);}
Facts play(){Facts f;f.inWorld=true;return f;}
}
int main(){
    // The hand-in card.
    {auto r=hand("shared_order_each");print("shared_order_each (rule allow)",r);
     CHECK(r.size()==5&&is(r,0,"HAND-IN: Main order"));
     CHECK(is(r,1,"On your back: 1 (case 1)"));
     CHECK(is(r,2,"Friends delivered: 1, <color name=yellow>yours lie here: case 4</color>"));
     CHECK(is(r,3,"<color name=yellow>Missing: 2</color> (case 2 Bob, case 3 ground)"));
     CHECK(is(r,4,"Confirm <ds-ficon name=actc_Decide> finishes for you; friends keep theirs."));}  // MUTANT_STORYCARDS_RULE says this for every rule
    {auto r=hand("terminal_ask");print("terminal_ask (rule ask)",r);
     CHECK(is(r,1,"On your back: 3 (cases 1, 2, 5)")&&is(r,2,"Friends delivered: 1 (case 5 by Cy)")&&is(r,3,"Missing: 2")&&is(r,3,"case 3 Bob, case 4 ground"));
     CHECK(is(r,4,"asks Bob & Cy (60 s).")&&is(r,5,"Then confirm again.")&&!has(r,"finishes for you"));}
    // The page hands them in as a part: nobody is asked, whatever the rule (live gs100).
    {auto d=golden("terminal_ask");const int i=handOrder(d);auto r=handCardRows(d,i,false,true);
     CHECK(is(r,4,"hands in what you carry.")&&is(r,5,"The order stays open for the other cases.")&&!has(r,"asks"));                    // MUTANT_STORYCARDS_PARTIAL
     storypanel::Facts f;f.inWorld=f.terminal=f.handPage=true;f.partial.insert(d.get("orders").items()[size_t(i)].get("mission").integer());
     CHECK(has(cards(d,f).hand,"hands in what you carry."));
     // Before the page has its list nothing is promised (live gs101: "No orders can be completed" stood beside "asks Porter").   MUTANT_STORYCARDS_EARLY_WORD
     f.partial.clear();f.handing=false;r=cards(d,f).hand;CHECK(r.size()==4&&!has(r,"Confirm")&&has(r,"Missing: 2"));}
    // A friend handed in: what this player has not picked up himself, the terminal does not take (live gs28).
    {auto r=hand("terminal_pick_up");print("terminal_pick_up",r);
     CHECK(is(r,1,"On your back: 1 (case 1)")&&is(r,2,"Friends delivered: 2, <color name=yellow>yours lie here: case 2</color>"));   // MUTANT_STORYCARDS_PICK_UP
     CHECK(is(r,3,"Missing: 0")&&is(r,4,"Pick them up, then confirm <ds-ficon name=actc_Decide>")&&!has(r,"hands in everything"));}
    {auto r=hand("terminal_all_rule");print("terminal_all_rule (rule all)",r);
     CHECK(has(r,"will not finish: every case is needed.")&&has(r,"Partial delivery is possible"));}
    {auto r=hand("terminal_alone");print("terminal_alone",r);
     CHECK(r.empty());Facts f=play();f.terminal=true;CHECK(handWhy(golden("terminal_alone"),f)=="only-you"&&handWhy(golden("terminal_ask"),f).empty());}   // MUTANT_STORYCARDS_ALONE: nobody else has it
    {auto r=hand("early_ask_mine");print("early_ask_mine (asked, waiting)",r);
     CHECK(has(r,"waits: you asked the group.")&&has(r,"1 of 2 agreed, 42 s left.")&&has(r,"where they are is not known yet"));}
    {auto r=hand("early_permit");print("early_permit (the group agreed)",r);
     CHECK(has(r,"finishes: the group agreed.")&&has(r,"Confirm again within 100 s."));}
    {auto d=golden("solo_no_order");CHECK(handOrder(d)==-1&&handCardRows(d,-1).empty());}
    {auto d=golden("not_shared");CHECK(handOrder(d)==-1);}
    // Nothing missing: confirm hands in everything.
    {auto d=golden("shared_order_each");json::Value orders=json::Value::array();json::Value o=d.get("orders").items()[0];json::Value units=o.get("units");units.set("missing",json::Value::array());units.set("pick_up",json::Value::array());o.set("units",units);orders.push(o);d.set("orders",orders);
     auto r=handCardRows(d,0);CHECK(has(r,"Missing: 0")&&has(r,"nothing is missing"));}
    // What this player delivered himself is not "delivered by friends".
    {auto d=golden("terminal_ask");json::Value orders=json::Value::array();json::Value o=d.get("orders").items()[0];json::Value cs=json::Value::array();
     for(auto& c:o.get("cases").items()){json::Value x=c;if(x.get("unit").integer()==3){x.set("where","delivered");x.set("delivered_by",d.get("me"));}cs.push(x);}o.set("cases",cs);orders.push(o);d.set("orders",orders);
     auto r=handCardRows(d,0);CHECK(is(r,2,"Friends delivered: 1 (case 5 by Cy)"));}               // MUTANT_STORYCARDS_FRIENDS: 2
    // Several by one friend are said once, and nothing in brackets for friends without a name.
    {const auto with=[](const std::vector<int64_t>& by){auto d=golden("terminal_ask");json::Value orders=json::Value::array();json::Value o=d.get("orders").items()[0];json::Value cs=json::Value::array();size_t i=0;
         for(auto& c:o.get("cases").items()){json::Value x=c;if(i<by.size()){x.set("where","delivered");x.set("mine",false);x.set("delivered_by",by[i]);}++i;cs.push(x);}
         json::Value units=o.get("units");units.set("missing",json::Value::array());o.set("units",units);o.set("cases",cs);orders.push(o);d.set("orders",orders);return handCardRows(d,0);};
     int64_t cy=0,bob=0;{auto d=golden("terminal_ask");for(auto& c:d.get("orders").items()[0].get("cases").items()){if(c.get("where").string()=="delivered")cy=c.get("delivered_by").integer();else if(!c.get("mine").boolean()&&c.get("holder").integer())bob=c.get("holder").integer();}}
     auto r=with({cy,bob,cy,cy,cy});CHECK(is(r,2,"Friends delivered: 5 (cases 1, 3, 4, 5 by Cy, case 2 b"));
     r=with({991,992,993,991,991});CHECK(is(r,2,"Friends delivered: 5")&&!is(r,2,"("));}
    // A player-typed name is never markup.
    {auto d=golden("terminal_ask");json::Value players=json::Value::array();for(auto& p:d.get("players").items()){json::Value q=p;if(p.get("name").string()=="Bob")q.set("name","<color name=red>Bob");players.push(q);}d.set("players",players);
     json::Value orders=json::Value::array();json::Value o=d.get("orders").items()[0];json::Value cs=json::Value::array();for(auto& c:o.get("cases").items()){json::Value x=c;if(x.get("holder_name").string()=="Bob")x.set("holder_name","<color name=red>Bob");cs.push(x);}o.set("cases",cs);orders.push(o);d.set("orders",orders);
     for(auto& r:handCardRows(d,0)){CHECK(r.find(u"<color name=red>")==std::u16string::npos);}
     CHECK(has(handCardRows(d,0),"&lt;color name=red"));}
    // The vote card.
    {auto r=vote("cutscene_voted");print("cutscene_voted (majority, you voted)",r);
     CHECK(r.size()==3&&is(r,0,"SKIP?")&&is(r,0,"2 of 3 voted . 2 needed . <color name=yellow>38 s</color>"));                    // MUTANT_STORYCARDS_NEEDED says 3 needed
     CHECK(is(r,1,"Voted: you & Bob . 1 waiting")&&is(r,2,"You voted . Hold F10 3 s = skip just for you"));}
    {auto r=vote("cutscene_majority");print("cutscene_majority (Bob voted, you have not)",r);
     CHECK(is(r,0,"1 of 3 voted . 2 needed")&&is(r,1,"Voted: Bob . 2 waiting")&&is(r,2,"Skip button = vote . Hold F10 3 s = skip just for you"));}
    {auto r=vote("cutscene_host");print("cutscene_host (the host decides)",r);
     CHECK(r.size()==3&&is(r,0,"The host decides (Bob)")&&is(r,1,"Voted: nobody yet")&&is(r,2,"Hold F10 3 s = skip just for you")&&!has(r,"needed"));}
    {Facts f;f.voteDecidedMs=0;auto r=vote("cutscene_voted",f);print("decided",r);CHECK(r.size()==1&&is(r,0,"<color name=yellow>Skipping for everyone</color>"));        // MUTANT_STORYCARDS_DECIDED
     f.voteDecidedMs=DecidedMs;CHECK(vote("cutscene_voted",f).size()==1);f.voteDecidedMs=DecidedMs+1;CHECK(vote("cutscene_voted",f).empty());}
    {auto r=vote("cutscene_decided");CHECK(r.empty());}                                                      // the document's own decided: nothing more to ask
    {auto d=golden("shared_order_each");Facts f=play();f.voteScene=true;CHECK(voteCardRows(d,f).empty());}  // no vote in the document: no card
    // Host rule with this player the host, and without the host.
    {auto d=golden("cutscene_host");json::Value players=json::Value::array();for(auto& p:d.get("players").items()){json::Value q=p;q.set("host",p.get("name").string()=="Ann");players.push(q);}d.set("players",players);
     Facts f=play();f.voteScene=true;auto r=voteCardRows(d,f);CHECK(is(r,0,"You decide, as the host")&&is(r,2,"Skip button = skip for everyone"));
     json::Value ds=json::Value::array();json::Value x=d.get("decisions").items()[0];x.set("host_in",false);ds.push(x);d.set("decisions",ds);r=voteCardRows(d,f);
     CHECK(is(r,0,"0 of 3 voted . 1 needed . the host is not here"));}
    // A live document (the host's game at the delivery terminal, story_early_finish ask, a friend carrying all four cases): the card was
    // never drawn there because the game's event test (Facts::cutscene) is true at the terminal's menu.
    {auto d=golden("live_terminal_ask");Facts f=play();f.terminal=true;f.cutscene=true;
     CHECK(handCardShown(f)&&handWhy(d,f).empty());                                                            // MUTANT_STORYCARDS_EVENT
     auto c=cards(d,f);print("live_terminal_ask",c.hand);
     CHECK(c.hand.size()==5&&is(c.hand,0,"HAND-IN: [Order No. 1] Smart Drug Delivery")&&is(c.hand,1,"On your back: 0")&&is(c.hand,2,"Missing: 4")&&is(c.hand,2,"cases 1, 2, 3, 4 Visiting Sam"));
     CHECK(is(c.hand,3,"asks Visiting Sam (60 s)."));
     Facts g=f;g.terminal=false;CHECK(handWhy(d,g)=="no-terminal");g=f;g.cardTerminal=false;CHECK(handWhy(d,g)=="switch-off");g=f;g.paused=true;CHECK(handWhy(d,g)=="paused");g=f;g.handPage=false;CHECK(handWhy(d,g)=="other-page"&&cards(d,g).hand.empty());   // MUTANT_STORYCARDS_EVERY_PAGE
     CHECK(handWhy(golden("solo_no_order"),f)=="no-shared-order");}
    // Nothing pending (everything on this porter's back, rule each): a shared order under way still gets its card.
    {auto d=golden("shared_order_each");json::Value orders=json::Value::array();json::Value o=d.get("orders").items()[0];json::Value cs=json::Value::array();
     for(auto& c:o.get("cases").items()){json::Value x=c;x.set("where","porter");x.set("holder",d.get("me"));x.set("mine",true);cs.push(x);}o.set("cases",cs);
     json::Value units=o.get("units");units.set("missing",json::Value::array());units.set("pick_up",json::Value::array());o.set("units",units);orders.push(o);d.set("orders",orders);
     json::Value bl=json::Value::array();d.set("blockers",bl);
     CHECK(storypanel::pendingOrder(d)==-1);auto r=handCardRows(d,handOrder(d));CHECK(handOrder(d)==0&&has(r,"Missing: 0")&&has(r,"nothing is missing"));}   // MUTANT_STORYCARDS_ORDER
    // When each card is drawn.
    {Facts f=play();CHECK(!handCardShown(f)&&!voteCardShown(f));                                              // MUTANT_STORYCARDS_SHOWN: the hand-in card with no terminal
     f.terminal=true;CHECK(handCardShown(f));
     {Facts g=f;g.cardTerminal=false;CHECK(!handCardShown(g));}{Facts g=f;g.box=true;CHECK(!handCardShown(g)&&handWhy(golden("terminal_ask"),g)=="box-open");}
     {Facts g=f;g.paused=true;CHECK(!handCardShown(g));}{Facts g=f;g.loading=true;CHECK(!handCardShown(g));}{Facts g=f;g.dead=true;CHECK(!handCardShown(g));}
     {Facts g=f;g.cutscene=true;CHECK(handCardShown(g));}{Facts g=f;g.inWorld=false;CHECK(!handCardShown(g));}
     Facts v=play();v.voteScene=true;CHECK(voteCardShown(v));v.cutscene=true;CHECK(voteCardShown(v));            // a cutscene is where it is drawn
     v.cardCutscene=false;CHECK(!voteCardShown(v));                                                            // MUTANT_STORYCARDS_SWITCH
     {Facts g=play();g.voteScene=true;g.paused=true;CHECK(!voteCardShown(g));}{Facts g=play();g.voteScene=true;g.loading=true;CHECK(!voteCardShown(g));}
     {Facts g=play();g.voteScene=true;g.dead=true;CHECK(!voteCardShown(g));}
     {Facts g=play();g.cutscene=true;CHECK(!voteCardShown(g));}}                                               // a cutscene with no vote has no card
    {   // Only an order that is handed in here: the one waiting for something elsewhere gives way to another, or to no card.
        auto d=golden("terminal_ask");const int64_t m=d.get("orders").items()[0].get("mission").integer();Facts f=play();f.terminal=true;
        CHECK(!cards(d,f).hand.empty());f.elsewhere={m};CHECK(cards(d,f).hand.empty()&&handWhy(d,f)=="handed-in-elsewhere");
        json::Value orders=json::Value::array(),o=d.get("orders").items()[0];orders.push(o);o.set("mission",m+1);orders.push(o);d.set("orders",orders);
        CHECK(handOrder(d,{m})==1&&handOrder(d,{m+1})==0&&handOrder(d,{m,m+1})==-1&&!cards(d,f).hand.empty());
        CHECK(!elsewhere({1000,2000,30},{1050,2050,30})&&elsewhere({1000,2000,30},{1000,2101,30})&&!elsewhere({NAN,0,0},{0,0,0}));}
    {auto d=golden("terminal_ask");Facts f=play();CHECK(cards(d,f).hand.empty()&&cards(d,f).vote.empty());f.terminal=true;CHECK(!cards(d,f).hand.empty()&&cards(d,f).vote.empty());
     auto c=golden("cutscene_voted");f=play();f.voteScene=true;f.cutscene=true;CHECK(cards(c,f).hand.empty()&&!cards(c,f).vote.empty());}
    // Every row fits the card and the element's text limit.
    for(const char* name:{"shared_order_each","terminal_ask","terminal_pick_up","terminal_alone","terminal_all_rule","early_ask_mine","early_permit","early_all_rule","early_question_to_me","together_waiting"}){
        auto d=golden(name);const int i=handOrder(d);if(i>=0){auto r=handCardRows(d,i);CHECK(r.size()<=HandRows);for(auto& x:r){CHECK(seen(x)<=CardVisible);CHECK(x.size()<=mod::hudtext::MaxRawChars);}}}
    for(const char* name:{"cutscene_voted","cutscene_majority","cutscene_host"}){for(auto& x:vote(name)){CHECK(seen(x)<=CardVisible);CHECK(x.size()<=mod::hudtext::MaxRawChars);}}
    if(failures){std::fprintf(stderr,"storycards: %d failure(s)\n",failures);return 1;}
    std::puts("storycards: ok");return 0;}
