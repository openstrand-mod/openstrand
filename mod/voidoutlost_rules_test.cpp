#include "voidoutlost_rules.h"
#include "../common/test_support.h"
using namespace mod::voidoutlost;
using P=std::array<double,3>;
static Table table(uint32_t counter,std::vector<Crater> c){Table t;t.readable=true;t.counter=counter;t.craters=std::move(c);return t;}
static Crater crater(uint32_t id,double x,double y,float r=75){Crater k;k.id=id;k.at={x,y,10};k.radius=r;return k;}
int main(){
    const std::set<uint32_t> none;
    // History is not a voidout: the first look only learns the table (a crater from before the game was loaded).
    {Watch w;w.look(table(5,{crater(4,0,0)}),none,1000);CHECK(w.events()==0&&!w.voidout({0,0,0},1000));
     // A crater that appears later is one; the porter inside it, now or a little later, lost the case in it.
     w.look(table(6,{crater(4,0,0),crater(6,100,100)}),none,2000);CHECK(w.events()==1);
     CHECK(w.voidout({100,100,0},2000)&&w.voidout({120,130,0},40000));
     // The same crater listed pending, then active, is one event; further looks do not make it twice.
     w.look(table(6,{crater(6,100,100)}),none,3000);w.look(table(6,{crater(6,100,100)}),none,4000);CHECK(w.events()==1);
     // Too far (radius 75 + margin 25: 100 m flat), a vertical offset does not count, the margin does.
     CHECK(!w.voidout({100,201,0},3000)&&w.voidout({100,199,0},3000)&&w.voidout({100,199,900},3000));
     // The window: one minute after the crater is too late; a time before it is never.
     CHECK(w.voidout({100,100,0},2000+WindowMs)&&!w.voidout({100,100,0},2001+WindowMs)&&!w.voidout({100,100,0},1500));}
    // A crater the mod queued for another player (group_voidouts) never counts, however near.
    {Watch w;w.look(table(5,{}),none,1000);w.look(table(6,{crater(6,0,0)}),{6},2000);CHECK(w.events()==0&&!w.voidout({0,0,0},2000));
     w.look(table(7,{crater(6,0,0),crater(7,10,10)}),{6},3000);CHECK(w.events()==1&&w.voidout({0,0,0},3000));}
    // An unreadable table changes nothing; a load (the counter goes down) forgets the old events and learns the new table.
    {Watch w;w.look(table(5,{}),none,1000);w.look(table(6,{crater(6,0,0)}),none,2000);CHECK(w.events()==1);
     Table bad;w.look(bad,none,3000);CHECK(w.events()==1);
     w.look(table(2,{crater(2,500,500)}),none,4000);CHECK(w.events()==0&&!w.voidout({0,0,0},4000));
     w.look(table(3,{crater(3,0,0)}),none,5000);CHECK(w.events()==1);}
    // The reason: the dead state alone, a voidout alone (the porter is not down), both (one answer, the voidout named), neither.
    {Watch w;const P here{0,0,0};w.look(table(1,{}),none,0);
     CHECK(w.why(true,here,1000)==Why::Down&&w.why(false,here,1000)==Why::None);
     w.look(table(2,{crater(2,10,0)}),none,2000);
     CHECK(w.why(false,here,3000)==Why::Voidout&&w.why(true,here,3000)==Why::Voidout&&w.why(true,P{500,0,0},3000)==Why::Down&&w.why(false,P{500,0,0},3000)==Why::None);
     CHECK(w.why(true,here,2000+WindowMs+1)==Why::Down);}
    // A case is told once, whichever way it was found; another case again.
    {Watch w;CHECK(w.report(7)&&!w.report(7)&&w.report(8)&&!w.report(8));w.forget();CHECK(w.report(7));}
    if(!failures)std::puts("voidout lost cargo checks passed");
    return failures?1:0;}
