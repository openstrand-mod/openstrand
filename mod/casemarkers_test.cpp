// Story case markers (casemarkers.h), without a game: the HUD marker of a ground case in range with its label, none far
// away; a friend's marker gaining the cases he holds; the map's pin set (added, stable, removed when the case is taken).
#include "casemarkers.h"
#include <cstdio>
#include <map>
#include <set>
#include "../common/test_support.h"
using namespace mod::casemarkers;
static Case groundCase(const char* id,int unit,double x,double y,double z,const char* owner="",const char* holderName=""){
    Case c;c.id=id;c.where="ground";c.mission=1000;c.unit=unit;c.owner=owner;c.holderName=holderName;c.at={x,y,z};return c;}
static Input base(){
    Input in;in.orders.insert(1000);in.numbers[1000]=7;in.porter={0,0,0};in.porterKnown=true;return in;}
int main(){
    CHECK(caseTag(0)==u"Case 1"&&caseTag(2)==u"Case 3");
    CHECK(groundLabel(1,u"Ann")==u"Case 2 . dropped by Ann"&&groundLabel(1,{})==u"Case 2");
    CHECK(friendLabel({2,0})==u"carries case 1, 3"&&friendLabel({1})==u"carries case 2");
    CHECK(pinLabel(1000,1,{{1000,7}})==u"Order 7 case 2 (ground)"&&pinLabel(1000,1,{})==u"Order 3e8 case 2 (ground)");
    CHECK((markId("u1000.1")>>48)==0x434d&&(pinId("u1000.1")>>48)==0x4d43&&markId("u1000.1")!=markId("u1000.2")&&markId("u1000.1")==markId("u1000.1"));
    {   // A ground case within 300 m: a marker with the dropper's name, and a pin. The same tick twice changes nothing.
        Tracker t;Input in=base();in.names["acctA"]=u"Ann";in.cases.push_back(groundCase("u1000.1",1,200,0,0,"acctA"));
        auto r=t.update(in);
        CHECK(r.ground.size()==1&&r.ground[0].key==markId("u1000.1")&&r.ground[0].at[0]==200);
        CHECK(r.ground[0].label==u"Case 2 . dropped by Ann");
        CHECK(r.pins.size()==1&&r.pins[0].key==pinId("u1000.1")&&r.pins[0].label==u"Order 7 case 2 (ground)");
        CHECK(r.added.size()==1&&r.added[0]==pinId("u1000.1")&&r.removed.empty());
        auto again=t.update(in);
        CHECK(again.added.empty()&&again.removed.empty()&&again.pins.size()==1&&again.pins[0].key==r.pins[0].key);
        // Without a known name: just the case.
        Input noname=base();noname.cases.push_back(groundCase("u1000.2",2,10,0,0));
        auto rn=Tracker{}.update(noname);CHECK(rn.ground.size()==1&&rn.ground[0].label==u"Case 3");
        // 300 m is in, beyond it is out; the pin stays (the map shows the whole world).
        Input far=base();far.cases.push_back(groundCase("u1000.3",3,300,0,0));
        CHECK(Tracker{}.update(far).ground.size()==1);
        far.cases[0].at={400,0,0};auto rf=Tracker{}.update(far);
        CHECK(rf.ground.empty()&&rf.pins.size()==1);   // 400 m: no marker
        // A case stopped being on the ground (taken): its pin is removed.
        Input taken=in;taken.cases[0].where="porter";taken.cases[0].holder="acctB";taken.cases[0].holderName="Bob";
        auto rt=t.update(taken);
        CHECK(rt.ground.empty()&&rt.pins.empty()&&rt.removed.size()==1&&rt.removed[0]==pinId("u1000.1")&&rt.added.empty());
    }
    {   // A friend holding cases of an order under way: text on his existing marker, never a marker or pin of its own.
        Input in=base();Friend f;f.key=0x4855000000000123ull;f.id="acctB";f.name=u"Bob";in.friends.push_back(f);
        Case a; a.id="u1000.0";a.where="porter";a.mission=1000;a.unit=0;a.holder="acctB";a.holderName="Bob";a.at={5,0,0};
        Case b=a;b.id="u1000.2";b.unit=2;
        in.cases={a,b};
        auto r=Tracker{}.update(in);
        CHECK(r.ground.empty()&&r.pins.empty());                     // never a pin or a second marker for a porter's case
        CHECK(r.friends.size()==1&&r.friends[0].key==f.key&&r.friends[0].text==u"carries case 1, 3");
        // A case of an order this game does not have under way: nothing.
        Input other=in;other.orders.clear();CHECK(Tracker{}.update(other).friends.empty());
        // The friend's marker is not there: nothing is made for him.
        Input nofriend=in;nofriend.friends.clear();CHECK(Tracker{}.update(nofriend).friends.empty());
        // A marker whose name matches the holder's, without the account id (the map names players, the ledger an account).
        Input byName=in;byName.friends[0].id.clear();CHECK(Tracker{}.update(byName).friends.size()==1);
        // His own cases never stand on a friend of the same name (live gs100: both were "Porter").
        Input own=byName;for(auto& c:own.cases){c.holder="acctA";c.mine=true;}CHECK(Tracker{}.update(own).friends.empty());                 // MUTANT_CASEMARKERS_MINE
    }
    {   // The log lines: a pin added once with its label and place, the marks line once per change, the removal.
        Tracker t;Input in=base();in.names["acctA"]=u"Ann";in.cases.push_back(groundCase("u1000.1",1,200.4,0,0,"acctA"));
        std::string last;auto r=t.update(in);auto lines=changeLines(r,last);
        CHECK(lines.size()==2);
        CHECK(lines.size()==2&&lines[0].rfind("CASEMARK pin added ",0)==0&&lines[0].find("\"Order 7 case 2 (ground)\" at 200,0,0")!=std::string::npos);
        CHECK(lines.size()==2&&lines[1]=="CASEMARK marks 1: \"Case 2 . dropped by Ann\" at 200,0,0");
        auto quiet=changeLines(t.update(in),last);CHECK(quiet.empty());   // the same tick: nothing
        Input taken=in;taken.cases[0].where="porter";taken.cases[0].holder="acctB";
        auto gone=changeLines(t.update(taken),last);
        CHECK(gone.size()==2&&gone[0].rfind("CASEMARK pin removed ",0)==0&&gone[1]=="CASEMARK marks 0");
        // A name with a quote or a control character stays on one line.
        Input odd=base();odd.names["x"]=u"A\"b\nc";odd.cases.push_back(groundCase("u1000.4",0,1,2,3,"x"));
        std::string l2;auto ol=changeLines(Tracker{}.update(odd),l2);
        CHECK(ol.size()==2&&ol[1]=="CASEMARK marks 1: \"Case 1 . dropped by A?b?c\" at 1,2,3");
    }
    if(failures){std::fprintf(stderr,"%u case markers oracle failures\n",failures);return 1;}
    std::puts("case markers oracles passed");return 0;
}
