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
    if(!failures)std::puts("cargoset: made near, told from his own, followed, not made twice, taken away");
    return failures?1:0;
}
