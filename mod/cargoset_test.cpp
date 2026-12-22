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
    if(!failures)std::puts("cargoset: made near, told from his own, followed, not made twice, taken away");
    return failures?1:0;
}
