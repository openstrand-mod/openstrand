#include "cargoset.h"
#include "../common/test_support.h"
using namespace mod::cargoset;
int main(){
    Set s;const std::vector<Want> w{{"o1",7,{10,0,0}},{"o2",7,{20,0,0}},{"far",7,{900,0,0}}};
    std::vector<Seen> r{{1,7,false,true,{0,0,0}},{2,7,true,false,{11,0,0}}};   // he carries one of the kind already, and one lies near
    auto a=s.step(w,true,r,{0,0,0},0);CHECK(a.make.size()==2&&a.pieces.size()==3&&!a.pieces[0].there);
    r.push_back({5,7,true,false,{10.5,0,0}});r.push_back({6,7,true,false,{20,1,0}});
    a=s.step(w,true,r,{0,0,0},100);CHECK(a.make.empty()&&a.pieces[0].there&&a.pieces[1].there&&!a.pieces[2].there&&!a.pieces[0].carried);
    r[2].lying=false;r[2].carried=true;a=s.step(w,true,r,{3,0,0},200);CHECK(a.pieces[0].carried&&a.pieces[0].at[0]==3&&!a.pieces[1].carried);   // only the job's own is told
    const auto six=r[3];r.erase(r.begin()+3);a=s.step(w,true,r,{0,0,0},300);CHECK(a.make.empty()&&a.pieces.size()==2&&a.lost==std::vector<std::string>{"o2"});   // lost: not made again
    r.push_back(six);a=s.step(w,true,r,{0,0,0},350);CHECK(a.pieces.size()==2&&a.lost.empty());      // its number used again is someone else's
    a=s.step(w,false,r,{0,0,0},400);CHECK(a.remove==std::vector<uint32_t>{5}&&s.idle());            // over: ours goes, his stays
    // Over before it was there: taken away when it comes.
    a=s.step({w[0]},true,{},{0,0,0},1000);CHECK(a.make.size()==1);a=s.step({w[0]},false,{},{0,0,0},1100);CHECK(!s.idle()&&a.remove.empty());
    a=s.step({w[0]},false,{{9,7,true,false,{10,0,0}}},{0,0,0},1200);CHECK(a.remove==std::vector<uint32_t>{9}&&s.idle());
    // Fallen through the ground before anyone had it: made again; carried down a hill and set down: left there.
    Set t;const std::vector<Want> one{{"o1",7,{10,0,100}}};a=t.step(one,true,{},{0,0,100},0);std::vector<Seen> f{{3,7,true,false,{10,0,99}}};a=t.step(one,true,f,{0,0,100},100);CHECK(a.pieces[0].there);
    f[0].at[2]=-12;a=t.step(one,true,f,{0,0,100},200);CHECK(a.remove==std::vector<uint32_t>{3}&&a.make.size()==1&&!a.pieces[0].there);
    f[0]={4,7,true,false,{10,0,99}};a=t.step(one,true,f,{0,0,100},300);f[0].carried=true;f[0].lying=false;a=t.step(one,true,f,{0,0,50},400);f[0].carried=false;f[0].lying=true;f[0].at[2]=40;a=t.step(one,true,f,{0,0,40},500);CHECK(a.remove.empty()&&a.pieces[0].there);
    // A draft: moved, it goes and comes again there; taken out, it goes; on its way, it is waited for.
    {Set d;const std::vector<Want> was{{"o1",7,{10,0,0}},{"o2",7,{20,0,0}}};a=d.step(was,true,{},{0,0,0},0);std::vector<Seen> l{{3,7,true,false,{10,0,0}},{4,7,true,false,{20,0,0}}};a=d.step(was,true,l,{0,0,0},100);CHECK(a.pieces[0].there&&a.pieces[1].there);
     const std::vector<Want> now{{"o1",7,{50,0,0}}};a=d.step(now,true,l,{0,0,0},200);CHECK(a.remove==std::vector<uint32_t>({3,4})&&a.make.size()==1&&a.make[0].at[0]==50);
     a=d.step({},true,{},{0,0,0},300);CHECK(a.remove.empty()&&!d.idle());a=d.step({},true,{{9,7,true,false,{50,0,0}}},{0,0,0},400);CHECK(a.remove.empty()||a.remove==std::vector<uint32_t>{9});a=d.step({},true,{{9,7,true,false,{50,0,0}}},{0,0,0},500);CHECK(d.idle());}
    // Arms: one taken comes back after a while, and again; what he took is his until the run is over. One used up comes back too; without `back` nothing does.
    {Set g;const std::vector<Want> w2{{"o1",7,{10,0,0},30},{"o2",8,{20,0,0}}};a=g.step(w2,true,{},{0,0,0},1000);std::vector<Seen> l{{3,7,true,false,{10,0,0}},{4,8,true,false,{20,0,0}}};CHECK(g.has(77,7,{11,0,0})&&!g.has(77,7,{30,0,0})&&!g.has(77,9,{10,0,0}));
     a=g.step(w2,true,l,{0,0,0},1500);CHECK(a.pieces[0].there&&g.has(3,7,{500,0,0})&&g.has(4,8,{0,0,0})&&!g.has(5,7,{10,0,0}));
     l[0].carried=l[1].carried=true;l[0].lying=l[1].lying=false;a=g.step(w2,true,l,{0,0,0},2000);CHECK(a.make.empty()&&a.pieces[0].carried);
     a=g.step(w2,true,l,{0,0,0},31000);CHECK(a.make.empty());a=g.step(w2,true,l,{0,0,0},32000);CHECK(a.make.size()==1&&a.make[0].id=="o1"&&a.remove.empty());
     l.push_back({9,7,true,false,{10,0,0}});a=g.step(w2,true,l,{0,0,0},32500);CHECK(a.pieces[0].there&&!a.pieces[0].carried&&g.has(3,7,{0,0,0})&&g.has(9,7,{0,0,0}));
     l.erase(l.begin());a=g.step(w2,true,l,{0,0,0},33000);CHECK(!g.has(3,7,{0,0,0})&&a.make.empty()&&a.lost.size()==1);     // the first one is used up: nothing comes for it, the second lies there
     l.pop_back();a=g.step(w2,true,l,{0,0,0},34000);CHECK(a.lost==std::vector<std::string>{"o1"}&&a.make.empty());a=g.step(w2,true,l,{0,0,0},64000);CHECK(a.make.size()==1);   // gone without being carried
     l.push_back({12,7,true,false,{10,0,0}});a=g.step(w2,true,l,{0,0,0},64500);l.back().carried=true;l.back().lying=false;a=g.step(w2,true,l,{0,0,0},65000);
     a=g.step({},false,l,{0,0,0},66000);CHECK(a.remove==std::vector<uint32_t>({12,4})&&g.idle());}
    // What he began with: one he carries is no reason for another, one that is gone is.
    {Set g;const std::vector<Want> w3{{"+1",7,{10,0,0},5,true},{"+2",7,{11,0,0},5,true}};a=g.step(w3,true,{},{10,0,0},1000);std::vector<Seen> l{{3,7,true,false,{10,0,0}},{4,7,true,false,{11,0,0}}};a=g.step(w3,true,l,{10,0,0},1500);
     CHECK(a.pieces.size()==2&&a.pieces[0].index==3&&a.pieces[1].index==4&&a.found.size()==2&&a.found[1].index==4);for(auto& x:l){x.carried=true;x.lying=false;}
     a=g.step(w3,true,l,{400,0,0},2000);a=g.step(w3,true,l,{400,0,0},60000);CHECK(a.make.empty()&&a.pieces[0].carried&&a.pieces[0].at[0]==400);
     l.pop_back();a=g.step(w3,true,l,{400,0,0},61000);CHECK(a.lost==std::vector<std::string>{"+2"}&&a.make.empty()&&a.pieces.size()==1);
     a=g.step(w3,true,l,{200,0,0},66000);CHECK(a.make.size()==1&&a.make[0].id=="+2"&&a.make[0].at[0]==11&&a.pieces.size()==2&&!a.pieces[1].there);
     l.push_back({9,7,true,false,{11,0,0}});a=g.step(w3,true,l,{200,0,0},66500);CHECK(a.pieces[1].there&&a.pieces[1].index==9);a=g.step({},false,l,{200,0,0},67000);CHECK(a.remove==std::vector<uint32_t>({3,9})&&g.idle());}
    // The crates of a run that everybody in it knows by their number: none is made while it has to wait; one that fell through the ground is put back, not made anew.
    {Set g;std::vector<Want> c{{"o1",7,{10,0,100}},{"o2",7,{20,0,100}}};c[0].number=1;c[1].number=2;c[1].wait=true;a=g.step(c,true,{},{0,0,100},0);
     CHECK(a.make.size()==1&&a.make[0].number==1&&a.pieces.size()==2&&!a.pieces[1].there&&a.pieces[1].number==2&&g.coming()==std::set<unsigned>{1}&&g.of(3,7,{10,1,100})&&g.of(3,7,{10,1,100})->number==1&&!g.of(3,7,{20,0,100}));
     std::vector<Seen> l{{3,7,true,false,{10,0,99}}};a=g.step(c,true,l,{0,0,100},500);CHECK(a.pieces[0].there&&a.pieces[0].number==1&&g.coming().empty()&&a.make.empty()&&g.of(3,7,{500,0,0})->number==1);
     l[0].at[2]=20;a=g.step(c,true,l,{0,0,100},1000);CHECK(a.remove.empty()&&a.make.empty()&&a.lift.size()==1&&a.lift[0].index==3&&a.lift[0].at==c[0].at);l[0].at[2]=100;a=g.step(c,true,l,{0,0,100},1500);CHECK(a.lift.empty()&&a.pieces[0].there);
     c[1].wait=false;a=g.step(c,true,l,{0,0,100},2000);CHECK(a.make.size()==1&&a.make[0].number==2);c[1].wait=true;l.push_back({4,7,true,false,{20,0,100}});a=g.step(c,true,l,{0,0,100},2500);CHECK(a.pieces[1].there&&a.pieces[1].number==2);}   // asked for before it had to wait
    // A save is loaded in the middle of a run: it holds none of the run's. What is gone is made again; what is still there, and what was lost before, is as it was.
    {Set g;const std::vector<Want> w4{{"+1",7,{10,0,0},5,true},{"o1",8,{20,0,0}},{"o2",8,{40,0,0}},{"o3",8,{60,0,0}}};a=g.step(w4,true,{},{10,0,0},0);a=g.step(w4,true,{},{10,0,0},1);
     std::vector<Seen> l{{3,7,true,false,{10,0,0}},{4,8,true,false,{20,0,0}},{5,8,true,false,{40,0,0}},{6,8,true,false,{60,0,0}}};a=g.step(w4,true,l,{10,0,0},500);CHECK(g.records()==std::vector<uint32_t>({3,4,5,6}));
     l.pop_back();a=g.step(w4,true,l,{10,0,0},1000);CHECK(a.lost==std::vector<std::string>{"o3"}&&g.records().size()==3&&g.loaded(l).empty());
     l={{5,8,true,false,{40,0,0}},{4,9,false,true,{0,0,0}}};CHECK(g.loaded(l)==std::vector<std::string>({"+1","o1"})&&g.records()==std::vector<uint32_t>{5});
     a=g.step(w4,true,l,{10,0,0},1500);CHECK(a.lost.empty()&&a.make.size()==2&&a.make[0].id=="+1"&&a.make[1].id=="o1"&&a.pieces.size()==3);}
    // An older save has something of his own of the same kind at that very number: it is his, not the run's.
    {Set g;const std::vector<Want> w5{{"o1",8,{20,0,0}}};a=g.step(w5,true,{},{10,0,0},0);std::vector<Seen> l{{4,8,true,false,{20,0,0},77}};a=g.step(w5,true,l,{10,0,0},500);CHECK(g.records()==std::vector<uint32_t>{4}&&g.loaded(l).empty());
     l={{4,8,false,true,{0,0,0},91}};CHECK(g.loaded(l)==std::vector<std::string>{"o1"}&&g.records().empty());}
    {std::vector<std::array<double,3>> p;for(unsigned i=0;i<40;++i)p.push_back(around({100,50,7},1,i));bool apart=true;
     for(size_t i=0;i<p.size();++i){const double r=std::hypot(p[i][0]-100,p[i][1]-50);apart&=r>1.3&&r<MatchMetres&&p[i][2]==7;for(size_t k=0;k<i;++k)apart&=std::hypot(p[i][0]-p[k][0],p[i][1]-p[k][1])>.85;}
     CHECK(apart&&std::fabs(std::atan2(p[0][0]-100,p[0][1]-50)-1)<1e-6);}
    if(!failures)std::puts("cargoset: made near, told from his own, followed, not made twice, taken away");
    return failures?1:0;
}
