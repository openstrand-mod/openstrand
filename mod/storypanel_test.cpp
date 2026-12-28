// The group story display's rows (storypanel.h) from the golden group story states (world/testdata/storystate): what the order
// strip and the group panel say for each scenario, when each is shown (cutscene, loading, photo mode, death, the pause menu),
// that player-typed names cannot become markup, the length of every row, and the colour and button glyph used. One mutant per
// protection (Makefile STORYPANEL_MUTANTS).
#include "storypanel.h"
#include "hudtext.h"
#include <cstdio>
#include <fstream>
#include <sstream>
#define TEST_LABEL "storypanel"
#include "../common/test_support.h"
using namespace mod::storypanel;
namespace {
std::string folder(){std::string f=__FILE__;auto slash=f.find_last_of('/');return (slash==std::string::npos?std::string("."):f.substr(0,slash))+"/../world/testdata/storystate/";}
json::Value golden(const std::string& name){std::ifstream f(folder()+name+".json");std::stringstream b;b<<f.rdbuf();if(b.str().empty()){std::fprintf(stderr,"missing golden %s\n",name.c_str());++failures;return {};}return json::parse(b.str());}
std::u16string u(const std::string& s){std::u16string o;for(char c:s)o+=char16_t(static_cast<unsigned char>(c));return o;}
bool has(const std::vector<std::u16string>& rows,const std::string& part){for(auto& r:rows)if(r.find(u(part))!=std::u16string::npos)return true;return false;}
size_t count(const std::vector<std::u16string>& rows,const std::string& part){size_t n=0;for(auto& r:rows)if(r.find(u(part))!=std::u16string::npos)++n;return n;}
// What a reader sees: the markup removed.
size_t seen(const std::u16string& r){size_t n=0;bool tag=false;for(size_t i=0;i<r.size();++i){if(r[i]==u'<'){tag=true;if(r.compare(i,12,u"<ds-ficon na")==0||r.compare(i,6,u"<icon ")==0)n+=2;continue;}if(tag){if(r[i]==u'>')tag=false;continue;}if(r.compare(i,4,u"&lt;")==0)i+=3;++n;}return n;}
Facts play(){Facts f;f.inWorld=true;return f;}
}
int main(){
    // The strip for each scenario.
    {auto d=golden("solo_no_order");CHECK(pendingOrder(d)==-1&&rows(d,play()).strip.empty()&&rows(d,play()).panel.empty());}
    {auto d=golden("not_shared");CHECK(pendingOrder(d)==-1);}
    // A named order is titled as the game titles it (live sa4: the panel said only "Main order").
    {auto d=golden("named_order");const int i=pendingOrder(d);CHECK(i==0);
     if(i==0){CHECK(has({stripRows(d,i).at(0)},"[Order No. 414] Smart Drug Delivery: "));CHECK(has(panelRows(d),"[Order No. 414] Smart Drug Delivery, destination"));}}   // MUTANT_STORYPANEL_TITLE
    // On a card of the overlay the name is whole, and the marks under it say how many cases there are.
    {auto d=golden("shared_order_each");auto orders=json::Value::array();for(auto o:d.get("orders").items()){o.set("name","Prototype Bot Delivery: Distribution Center South of Lake Knot City");o.set("number",int64_t(24));orders.push(o);}d.set("orders",orders);
     auto f=play();const auto narrow=rows(d,f).strip;f.roomy=true;const auto card=rows(d,f).strip;
     CHECK(card.size()==narrow.size()&&has({card[0]},"[Order No. 24] Prototype Bot Delivery: Distribution Center South of Lake Knot City")&&!has({card[0]},"4 cases")&&card[1]==narrow[1]);
     CHECK(has({narrow[0]},"Distribution Cen..: 4 cases"));}
    {auto d=golden("shared_order_each");const int i=pendingOrder(d);CHECK(i==0);auto s=stripRows(d,i);
     CHECK(s.size()==3&&has({s[0]},"Main order: 4 cases, 1 delivered"));
     CHECK(has({s[1]},"[Y][B][g][+]")&&has({s[1]},"You 1, Bob 1, on the ground 1, delivered 1"));      // letters first: the holder of each case
     CHECK(has({s[2]},"<color name=yellow>Still to pick up: 1 case</color>")&&!has(s,"Missing")&&!has({s[2]},"Bob"));}   // MUTANT_STORYPANEL_PICKUP: Bob's case is on its way, not missing; the one colour, on the words
    {auto d=golden("together_waiting");auto s=stripRows(d,pendingOrder(d));
     CHECK(has(s,"Meet at the destination")&&has(s,"2 of 3 there")&&has(s,"waiting for Bob"));}
    {auto d=golden("together_not_there");auto s=stripRows(d,pendingOrder(d));CHECK(has(s,"Go to the destination")&&!has(s,"waiting for"));}
    {auto d=golden("together_everyone_here");auto s=stripRows(d,pendingOrder(d));CHECK(has(s,"Everyone is here")&&has(s,"<ds-ficon name=actc_Decide>"));}
    {auto d=golden("early_question_to_me");auto s=stripRows(d,pendingOrder(d));
     CHECK(has(s,"Bob asks to finish early")&&has(s,"hold F10 to agree")&&has(s,"<color name=yellow>50 s</color>"));}   // the countdown is the document's
    {auto d=golden("early_ask_mine");auto s=stripRows(d,pendingOrder(d));CHECK(has(s,"Asked to finish early: 1 of 2 agreed")&&has(s,"42 s"));}
    {auto d=golden("early_answered");auto s=stripRows(d,pendingOrder(d));CHECK(has(s,"You agreed to finish early"));}
    {auto d=golden("early_permit");auto s=stripRows(d,pendingOrder(d));CHECK(has(s,"The group agreed")&&has(s,"<ds-ficon name=actc_Decide>")&&has(s,"100 s"));}
    {auto d=golden("stale_and_older_server");auto p=panelRows(d);CHECK(has(p,"This server is older")&&has(p,"(no news)"));}
    {auto d=golden("server_offline");auto p=panelRows(d);CHECK(has(p,"Server not reachable"));}
    {auto d=golden("host_save_pending");CHECK(has(panelRows(d),"The host is saving"));}
    {auto d=golden("cutscene_majority");CHECK(has(panelRows(d),"No shared story order")&&has(panelRows(d),"Cutscene skip: majority skips"));}
    // Orders of one case each are not "no shared order": each has his own case. One with more cases among them keeps the old line.
    {auto d=golden("not_shared");CHECK(has(panelRows(d),"No shared story order")&&!has(panelRows(d),"one case each"));
     auto one=json::Value::array();one.push(json::parse(d.get("orders").items().at(0).dump()));d.set("orders",one);
     CHECK(has(panelRows(d),"one case each")&&has(panelRows(d),"The group menu")&&!has(panelRows(d),"No shared story order"));}
    // The panel for each scenario.
    {auto d=golden("shared_order_each");auto p=panelRows(d);
     CHECK(has({p[0]},"GROUP STORY")&&has({p[0]},"Ann"));
     CHECK(has(p,"[Y] Case 1: on your back")&&has(p,"[B] Case 2: Bob carries it")&&has(p,"[g] Case 3: on the ground")&&has(p,"[+] Case 4: delivered by Bob"));
     CHECK(has(p,"You: under way, carries 1 case")&&has(p,"Bob: under way, carries 1 case"));
     CHECK(has(p,"Rules for finishing: finish alone")&&has(p,"Early finish: as the game allows"));
     CHECK(has(p,"You can:")&&has(p,"Hand in at the terminal <ds-ficon name=actc_Decide> (2 cases missing)"));
     CHECK(p.size()<=PanelRows);}
    {auto d=golden("early_question_to_me");auto p=panelRows(d);
     CHECK(has(p,"Bob asks to finish early")&&has(p,"agreed: nobody yet; waiting for you")&&has(p,"You can agree: hold F10"));
     CHECK(has(p,"Agree to finish early: hold F10"));}
    {auto d=golden("early_answered");auto p=panelRows(d);CHECK(!has(p,"Agree to finish early"));}      // answered: no option to answer again
    {auto d=golden("early_all_rule");auto p=panelRows(d);CHECK(has(p,"every case is needed")&&has(p,"partial delivery"));}
    {auto d=golden("not_shared");auto p=panelRows(d);CHECK(!has(p,"Hand in"));}                         // options of an order the panel does not show are not listed
    {auto d=golden("early_ask_mine");auto p=panelRows(d);CHECK(has(p,"You asked to finish early")&&has(p,"agreed: Bob; waiting for Cy")&&has(p,"(already asked)"));}
    {auto d=golden("together_waiting");auto p=panelRows(d);CHECK(has(p,"You: at the destination (ready)")&&has(p,"Bob: under way")&&has(p,"Wait for the others"));}
    // A replay says so.
    {auto d=golden("shared_order_each");d.set("source","replay");CHECK(has({panelRows(d)[0]},"(replay)"));}
    // A friend handed in and this player's own copy lies at the destination: the strip says so.
    {auto d=golden("terminal_pick_up");auto r=stripRows(d,0);CHECK(has(r,"Pick up at the destination: 1 case")&&has(r,"then hand in"));
     // The friend had them all: nothing is missing and nothing is in the way, and the order is still this player's to finish.
     auto o=json::parse(d.get("orders").items().at(0).dump());auto units=json::parse(o.get("units").dump());units.set("missing",json::Value::array());o.set("units",units);
     auto orders=json::Value::array();orders.push(o);d.set("orders",orders);d.set("blockers",json::Value::array());d.set("decisions",json::Value::array());CHECK(pendingOrder(d)==0&&has(stripRows(d,pendingOrder(d)),"Pick up at the destination"));
     // One hand-in for everyone: nothing to fetch, it finishes itself.
     auto own=o;own.set("by_itself",true);orders=json::Value::array();orders.push(own);d.set("orders",orders);
     CHECK(has(stripRows(d,0),"finished for you in a moment")&&!has(stripRows(d,0),"Pick up at the destination"));
     units.set("pick_up",json::Value::array());o.set("units",units);orders=json::Value::array();orders.push(o);d.set("orders",orders);CHECK(pendingOrder(d)==-1);}
    // Several orders: the one nearest to finishing first; at most two; each its number.
    {auto d=golden("shared_order_each");auto second=d.get("orders").items()[0];second.set("mission",int64_t(2000));
     json::Value units=json::Value::object();units.set("total",int64_t(2));units.set("delivered_here",json::Value::array());units.set("delivered_group",json::Value::array());units.set("missing",json::Value::array());
     second.set("units",units);json::Value cases=json::Value::array();second.set("cases",cases);
     json::Value orders=json::Value::array();orders.push(d.get("orders").items()[0]);orders.push(second);
     json::Value third=second;third.set("mission",int64_t(3000));orders.push(third);d.set("orders",orders);
     auto p=panelRows(d);CHECK(count(p,"Main order")==2);CHECK(has({p[1]},"Main order 1, destination known, 2 cases"));   // the order with nothing missing first
     CHECK(has(p,"Main order 2, destination known, 2 cases")&&!has(p,"Main order 3")&&!has(p,"4 cases"));   // the third kept, the one with cases missing left out of two
     auto s=stripRows(d,0);CHECK(has({s[0]},"(1 of 3 orders)"));}
    // Two pending orders: the one with a question open is the strip's.
    {auto d=golden("early_question_to_me");json::Value first=d.get("orders").items()[0];first.set("mission",int64_t(1999));
     json::Value orders=json::Value::array();orders.push(first);orders.push(d.get("orders").items()[0]);d.set("orders",orders);
     json::Value blockers=d.get("blockers");json::Value b=json::Value::object();b.set("code","missing_units");b.set("mission",int64_t(1999));blockers.push(b);d.set("blockers",blockers);
     CHECK(pendingOrder(d)==1);}
    // A name typed by a player is never markup, in the strip or the panel; it is cut to 16 characters.
    {auto d=golden("shared_order_each");
     json::Value players=json::Value::array();
     for(auto& p:d.get("players").items()){json::Value q=p;if(p.get("name").string()=="Bob")q.set("name","<color name=red>Bob");players.push(q);}
     d.set("players",players);
     json::Value orders=json::Value::array();json::Value o=d.get("orders").items()[0];json::Value cs=json::Value::array();
     for(auto& c:o.get("cases").items()){json::Value x=c;if(x.get("holder_name").string()=="Bob")x.set("holder_name","<color name=red>Bob");cs.push(x);}o.set("cases",cs);orders.push(o);d.set("orders",orders);
     for(const auto& rowsOf:{stripRows(d,0),panelRows(d)})for(auto& r:rowsOf){
         CHECK(r.find(u"<color name=red>")==std::u16string::npos);}
     CHECK(has(stripRows(d,0),"&lt;color name=red"));CHECK(has(panelRows(d),"&lt;color name=r"));
     CHECK(shortName("Abcdefghijklmnopqrstuvwxyz")=="Abcdefghijklmnop.."&&shortName("")=="a friend"&&shortName("Bob")=="Bob");
     {std::string e,w;for(int i=0;i<17;++i)e+="\xc3\xa9";for(int i=0;i<16;++i)w+="\xc3\xa9";CHECK(shortName(e)==w+"..");}}
    // Many cases and players: rows stay within the budget, with a line saying what was left out.
    {auto d=golden("shared_order_each");json::Value orders=json::Value::array();json::Value o=d.get("orders").items()[0];
     json::Value cs=json::Value::array();for(int i=0;i<20;++i){json::Value x=o.get("cases").items()[2];x.set("unit",int64_t(i));cs.push(x);}o.set("cases",cs);
     json::Value ps=json::Value::array();for(int i=0;i<12;++i){json::Value x=o.get("participants").items()[1];x.set("party",int64_t(500+i));ps.push(x);}o.set("participants",ps);
     orders.push(o);d.set("orders",orders);auto p=panelRows(d);
     CHECK(p.size()<=PanelRows&&has(p,"and 12 more cases")&&has(p,"and 6 more"));
     auto s=stripRows(d,0);CHECK(s.size()<=StripRows&&!has(s,"[g][g][g]"));}                              // over 12 cases: counts only
    // Every row fits what a reader can see and the element's text limit, in every scenario.
    for(const char* name:{"shared_order_each","together_waiting","together_not_there","together_everyone_here","early_question_to_me","early_ask_mine","early_answered","early_permit","early_all_rule","server_offline","stale_and_older_server","host_save_pending","cutscene_majority","not_shared","solo_no_order","server_view"}){
        auto d=golden(name);for(auto& r:panelRows(d)){CHECK(seen(r)<=PanelVisible);CHECK(r.size()<=mod::hudtext::MaxRawChars);}
        const int i=pendingOrder(d);if(i>=0)for(auto& r:stripRows(d,i)){CHECK(seen(r)<=StripVisible);CHECK(r.size()<=mod::hudtext::MaxRawChars);}
    }
    // When each is shown.
    {Facts f=play();CHECK(stripShown(f)&&!panelShown(f));
     f.held=true;CHECK(panelShown(f)&&!stripShown(f));                                                    // the panel replaces the strip
     f.paused=true;CHECK(!panelShown(f));                                                                 // in play only
     Facts g=play();g.paused=true;CHECK(!stripShown(g));
     {Facts t=play();t.tracker=true;CHECK(!stripShown(t));t.held=true;CHECK(panelShown(t));}   // the game's own list first: MUTANT_STORYPANEL_TRACKER; the key still shows the panel
     for(int k=0;k<5;++k){Facts h=play();h.held=true;(k==0?h.cutscene:k==1?h.loading:k==2?h.photoMode:k==3?h.dead:h.inWorld)=(k==4?false:true);
         CHECK(!panelShown(h));Facts s=h;s.held=false;CHECK(!stripShown(s));}}
    {auto d=golden("shared_order_each");Facts f=play();CHECK(!rows(d,f).strip.empty()&&rows(d,f).panel.empty());
     f.held=true;CHECK(rows(d,f).strip.empty()&&!rows(d,f).panel.empty());
     Facts none;CHECK(rows(d,none).strip.empty()&&rows(d,none).panel.empty());}
    // The colour is one named colour and every tag is closed.
    {for(const char* name:{"shared_order_each","early_question_to_me","early_permit","together_waiting"}){auto d=golden(name);
         for(auto& r:panelRows(d)){size_t open=0,close=0;for(size_t i=0;i<r.size();++i){if(r.compare(i,7,u"<color ")==0){++open;CHECK(r.compare(i,19,u"<color name=yellow>")==0);}if(r.compare(i,8,u"</color>")==0)++close;}CHECK(open==close);}}}
    if(failures){std::fprintf(stderr,"storypanel: %d failure(s)\n",failures);return 1;}
    std::puts("storypanel: ok");return 0;}
