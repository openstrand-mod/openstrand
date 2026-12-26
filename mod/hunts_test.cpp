#include "hunts.h"
#include "enemyhit.h"
#include "../common/test_support.h"
#include <cmath>
#include <limits>
#include <set>
using namespace mod::hunts;namespace ht=mod::huntertar;namespace hc=mod::game::HunterCrowd;
static ht::CrowdInfo crowd(uint8_t state,bool local){ht::CrowdInfo c;c.complete=c.classProven=c.localKnown=true;c.local=local;c.state=state;c.kind=hc::KindGold;c.centre={10,20,30};c.area=0x700;c.comp=0x1000;return c;}
static void wire(){
    Said s;s.dragged=true;s.kind=2;s.at={-1234.56,7890.12,-3.4};const auto b=encode(s);CHECK(b.size()==SaidBytes);const auto d=decode(b);
    CHECK(d&&d->dragged&&d->kind==2);if(d)for(int i=0;i<3;++i)CHECK(std::fabs(d->at[size_t(i)]-s.at[size_t(i)])<.006);
    auto bad=b;bad.pop_back();CHECK(!decode(bad));bad=b;bad[0]=2;CHECK(!decode(bad));bad=b;bad[1]=2;CHECK(!decode(bad));bad=b;bad[2]=9;CHECK(!decode(bad));
    s.at[1]=std::numeric_limits<double>::quiet_NaN();CHECK(encode(s).empty());
    // In the enemies' message beside everything else, and once only.
    namespace ea=mod::enemyact;ea::Payload p;p.hunt=b;p.able=1;const auto w=ea::encodeAct(p);const auto q=ea::decodeAct(w.data(),w.size());CHECK(q&&q->hunt==b&&q->able==1);
    auto twice=w;twice.insert(twice.end(),{ea::SectionHunt,1,0,7});CHECK(!ea::decodeAct(twice.data(),twice.size()));
    p.hunt.assign(ea::HuntBytesMax+1,1);bool threw=false;try{ea::encodeAct(p);}catch(const std::invalid_argument&){threw=true;}CHECK(threw);}
static void mineIs(){
    ht::HunterSnapshot h;h.crowdList=ht::ListRead::Read;const Vec3 him{1,2,3};CHECK(!own(h,him));
    h.crowds={crowd(hc::Hunts,false)};CHECK(!own(h,him));                                                       // somebody else's, shown here: never said on
    h.crowds.push_back(crowd(hc::Hunts,true));auto s=own(h,him);CHECK(s&&!s->dragged&&s->kind==hc::KindGold&&s->at[0]==10);
    h.crowds[1].state=hc::Holds;s=own(h,him);CHECK(s&&s->dragged&&s->at==him);h.crowds[1].state=hc::Leaves;CHECK(!own(h,him));
    h.crowds[1].state=hc::Hunts;h.crowdList=ht::ListRead::Busy;CHECK(!own(h,him));
    // Of those this mod made, only one that is nobody's is ever written to.
    h.crowdList=ht::ListRead::Read;CHECK(!mine(h,0x700));h.crowds[0].targetIsNoActor=true;CHECK(mine(h,0x700)==&h.crowds[0]);CHECK(!mine(h,0x701)&&!mine(h,0));h.crowds[0].state=hc::Leaves;CHECK(!mine(h,0x700));}
static void others(){
    Others o;std::set<uint64_t> up;const auto is=[&](uint64_t p){return up.count(p)>0;};const Vec3 me{0,0,0};const auto at=[](double x){Said s;s.at={x,0,0};return s;};
    o.hear(1,at(100),1000);o.hear(2,at(160),1000);auto d=o.due(me,is,1000);CHECK(d.size()==1&&d.count(1));
    up={1,2};CHECK(o.due(me,is,1000).size()==2);up.clear();CHECK(o.due(me,is,1000+SilentMs).size()==1);CHECK(o.due(me,is,1001+SilentMs).empty()&&o.size()==0);
    for(uint64_t p=1;p<=9;++p)o.hear(p,at(100-double(p)),5000);d=o.due(me,is,5000);CHECK(d.size()==ShowMax&&d.count(9)&&!d.count(1));}
int main(){wire();mineIs();others();if(!failures)std::puts("hunts: what is said of one, and which of the others' are shown");return failures?1:0;}
