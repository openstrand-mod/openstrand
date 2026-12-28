// The first visits to a server (welcome.h): when the card stands, what is ticked, and when it never comes again.
#include "../common/test_support.h"
#include "welcome.h"
using namespace mod::welcome;
int main(){
    Guide g;CHECK(!g.over()&&!g.shown(1000));g.inWorld(1000);CHECK(!g.shown(1000)&&!g.changed());g.inWorld(1000+SettleMs);const uint64_t t=1000+SettleMs;
    CHECK(g.shown(t)&&g.changed()&&!g.changed()&&g.title()=="Welcome");auto r=g.rows({"F11","X","F11","F6"});CHECK(r.size()==4&&r[0].key=="F11"&&r[1].key=="X"&&r[3].key=="F6"&&!r[0].done);
    CHECK(g.shown(t+ShowMs-1)&&!g.shown(t+ShowMs));
    g.saw(Find,t+ShowMs-10);r=g.rows({"F11","X","F11","F6"});CHECK(r[0].done&&!r[1].done&&g.shown(t+ShowMs+1000)&&g.changed()&&!g.over());                              // he tries things: it stays a while longer
    g.saw(Find,t+ShowMs);CHECK(!g.changed());const auto kept=g.kept();
    {Guide b(kept);CHECK(!b.over()&&b.rows({"a","b","c","d"})[0].done);b.inWorld(1);b.inWorld(1+SettleMs);uint64_t n=1+SettleMs;b.saw(Say,n);b.saw(Build,n);CHECK(b.title()=="Welcome");b.saw(Play,n+5);CHECK(b.title()=="You know your way around"&&b.shown(n+6)&&!b.shown(n+5+DoneMs));
     CHECK(Guide(b.kept()).over());}
    // Three visits without a try, and it is over; what the server does not have is not on it, and does not keep it.
    {std::string k;for(unsigned i=0;i<VisitsMost;++i){Guide v(k);CHECK(!v.over());v.inWorld(1);v.inWorld(1+SettleMs);k=v.kept();}CHECK(Guide(k).over());Guide v(k);v.inWorld(1);v.inWorld(1+SettleMs);CHECK(!v.shown(1+SettleMs));}
    {Guide v("",1u<<Find|1u<<Build);CHECK(v.rows({"a","b","c","d"}).size()==2);v.inWorld(1);v.inWorld(1+SettleMs);v.saw(Find,2+SettleMs);v.saw(Build,3+SettleMs);CHECK(v.title()!="Welcome");CHECK(Guide("",0).over()&&!Guide("nonsense").over());}
    {Guide v;const auto r=v.rows({"F1","X","F4","B"},true);CHECK(r.size()==4&&r[0].key=="F1"&&r[0].text.find("co-op key")!=std::string::npos&&r[2].text.find("carries")!=std::string::npos&&v.rows({"F1"},true).size()==1);const auto m=v.rows({"F1","X","F4","B"},true,true);CHECK(m[2].key=="F4"&&m[2].text.find("menu")!=std::string::npos&&m[0].text==r[0].text&&v.rows({"F11","X","F11","F6"},false,true)[2].text.find("menu")==std::string::npos);}
    {Guide v;v.lead(Build);auto r=v.rows({"F11","X","F11","F6"});CHECK(r.size()==4&&r[0].key=="F6"&&r[1].key=="F11"&&r[2].key=="X");}   // what he came for stands first
    if(failures)return 1;
    std::puts("welcome: the card of the first visits");return 0;}
