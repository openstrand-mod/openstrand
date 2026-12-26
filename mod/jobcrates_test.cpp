#include "jobcrates.h"
#include "../common/test_support.h"
using namespace mod::jobcrates;using mod::cargoset::Want;using Now=mod::caseledger::Core::CrateNow;
static std::vector<Want> wants(){std::vector<Want> w{{"o1",7,{10,0,100}},{"o2",7,{20,0,100}},{"far",7,{900,0,100}}};for(unsigned i=0;i<w.size();++i)w[i].number=i+1;return w;}
static Now now(Now::Is is,double x,uint64_t slot=0){Now n;n.is=is;n.at={x,100,0};n.slot=slot;return n;}
static void turns(){
    Crates c;auto w=wants();const Vec3 me{0,0,100};const auto waits=[&]{std::string s;for(auto& x:w)s+=x.wait?'w':'m';return s;};
    c.turns(Books::Own,false,w,{},me,{},9,1000);CHECK(waits()=="mmm");
    c.turns(Books::Asked,false,w,{},me,{},9,1000);CHECK(waits()=="www");c.turns(Books::Asked,false,w,{},me,{},9,60000);CHECK(waits()=="www");c.turns(Books::Asked,true,w,{},me,{},9,1000);CHECK(waits()=="mmm");       // until the server has answered only who began it makes any
    // Known: who began it at once; what is made, whoever has it now, or gone for good is made by nobody.
    c.turns(Books::Known,true,w,{{2,now(Now::Others,20)}},me,{},9,1000);CHECK(waits()=="mwm");c.turns(Books::Known,true,w,{{1,now(Now::Gone,0)}},me,{},9,1000);CHECK(waits()=="wmm");
    // Somebody else: near it for three seconds, or fifteen while one who comes first is there: nearer than he is, or the one who began it anywhere near.
    c.clear();c.turns(Books::Known,false,w,{},me,{},9,1000);CHECK(waits()=="www");c.turns(Books::Known,false,w,{},me,{},9,3900);CHECK(waits()=="www");c.turns(Books::Known,false,w,{},me,{},9,4000);CHECK(waits()=="mmw");
    c.turns(Books::Known,false,w,{},me,{{5,{25,0,100}}},9,4000);CHECK(waits()=="mww");c.turns(Books::Known,false,w,{},me,{{9,{-200,0,100}}},9,4000);CHECK(waits()=="www");c.turns(Books::Known,false,w,{},me,{{5,{-200,0,100}}},9,4000);CHECK(waits()=="mmw");
    c.turns(Books::Known,false,w,{},me,{{9,{-200,0,100}}},9,16000);CHECK(waits()=="mmw");
    // Counted down: who began it makes them, nobody else, however long it takes; and the while begins with the run.
    c.clear();c.turns(Books::Known,true,w,{},me,{},9,1000,true);CHECK(waits()=="mmm");c.clear();c.turns(Books::Known,false,w,{},me,{},9,1000,true);CHECK(waits()=="www");c.turns(Books::Known,false,w,{},me,{},9,30000,true);CHECK(waits()=="www");
    c.turns(Books::Known,false,w,{},me,{},9,32000);CHECK(waits()=="www");c.turns(Books::Known,false,w,{},me,{},9,33000);CHECK(waits()=="mmw");
    // Gone from there, the while begins anew.
    c.turns(Books::Known,false,w,{},{5000,0,100},{},9,17000);c.turns(Books::Known,false,w,{},me,{},9,18000);CHECK(waits()=="www");
}
static void told(){
    Crates c;const auto w=wants();std::map<uint64_t,Place> at;const PlaceOf place=[&](uint32_t index,uint64_t slot)->std::optional<Place>{const auto i=at.find(slot?slot:index);if(i==at.end())return std::nullopt;return i->second;};
    std::vector<mod::cargoset::Piece> own{{"o1",{10,0,100},true,false,3,1},{"o2",{20,0,100},false,false,0,2}};
    // Its own: one that lies there is his, one lost is left out, one to come is where it will be.
    auto v=c.pieces(Books::Own,w,own,{},place);CHECK(v.size()==2&&v[0].number==1&&v[0].there&&v[0].his&&!v[0].carried&&v[0].at.x==10&&v[0].at.y==100&&!v[1].there&&!v[1].his&&v[1].at.x==20);
    at[3]={{55,6,90},true};v=c.pieces(Books::Own,w,own,{},place);CHECK(v[0].carried&&v[0].at.x==55&&v[0].at.y==90&&v[0].at.z==6);
    // By the ledger: with him, set down by him, taken by somebody else, set down by them; and by a MULE.
    c.clear();at.clear();at[77]={{30,0,100},true};Ledger l{{1,now(Now::Mine,10,77)},{2,now(Now::Others,20)},{3,now(Now::Lies,900)}};v=c.pieces(Books::Known,w,{},l,place);
    CHECK(v.size()==3&&v[0].there&&v[0].carried&&v[0].his&&!v[0].others&&v[0].at.x==30&&v[1].there&&v[1].others&&!v[1].his&&!v[1].carried&&v[2].there&&!v[2].others&&!v[2].his&&v[2].at.x==900&&v[2].at.y==100);
    at[77]={{31,0,100},false};l[1]=now(Now::Lies,31,77);v=c.pieces(Books::Known,w,{},l,place);CHECK(v[0].there&&v[0].his&&!v[0].carried&&v[0].at.x==31);
    l[1]=now(Now::Others,35);v=c.pieces(Books::Known,w,{},l,place);CHECK(v[0].others&&!v[0].his);l[1]=now(Now::Lies,40);v=c.pieces(Books::Known,w,{},l,place);CHECK(v[0].there&&!v[0].his&&!v[0].others&&v[0].at.x==40);
    l[1]=now(Now::Mule,45);v=c.pieces(Books::Known,w,{},l,place);CHECK(!v[0].there&&!v[0].others&&!v[0].carried&&v[0].at.x==45);
    l[1]=now(Now::Gone,0);v=c.pieces(Books::Known,w,{},l,place);CHECK(v.size()==2&&v[0].number==2);
    // Made here and not in the ledger yet: as it is here; his once he has had it. The ledger has it lying, and it is on his back already.
    at.clear();c.clear();own[0].there=true;v=c.pieces(Books::Known,w,own,{},place);CHECK(v[0].there&&!v[0].his);own[0].carried=true;v=c.pieces(Books::Known,w,own,{},place);CHECK(v[0].carried&&v[0].his);
    c.clear();at[77]={{30,0,100},true};v=c.pieces(Books::Known,w,own,{{1,now(Now::Lies,10,77)}},place);CHECK(v[0].carried&&v[0].his&&v[0].at.x==30);
}
int main(){turns();told();if(!failures)std::puts("jobcrates: who makes them, and what the run is told of each");return failures?1:0;}
