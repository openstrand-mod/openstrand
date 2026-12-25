#include "scenery.h"
#include "../common/test_support.h"
#include <cmath>
#include <set>
using namespace mod::scenery;
// arenaload.cpp and entityspawn.cpp are the game's side: not reached here (nativeApi throws off Windows).
struct World {
    std::map<uint64_t,std::string> open;std::map<uint64_t,uint64_t> entity;std::set<uint64_t> live;std::vector<std::string> order;uint64_t next=1;
    std::map<uint64_t,bool> softs;std::set<uint64_t> hidden;std::vector<Box> marked;bool fileComes=true,entityComes=true,fills=true,exists=true;unsigned asked=0,moved=0;double spawnedAt=0;float filledFor=0;   // how long the rows of the last spawn were; for which size it was made
    Api api(){Api a;
        a.open=[this](const std::string& l,const Uuid&,std::string& why)->uint64_t{++asked;if(!exists){why="the game has no such file";return 0;}for(auto& [t,o]:open)CHECK(o!=l);open[next]=l;return next++;};
        a.file=[this](uint64_t f,std::string&){CHECK(open.count(f));return fileComes?File::Ready:File::Loading;};
        a.close=[this](uint64_t f){CHECK(open.erase(f)==1);order.push_back("close");};
        a.spawn=[this](const mod::puppet::Transform& t){spawnedAt=scaleOf(t);entity[next]=0;return next++;};
        a.poll=[this](uint64_t t,uint64_t& e){if(!entityComes)return mod::entityspawn::Poll::Loading;e=entity[t]=t+1000;live.insert(e);return mod::entityspawn::Poll::Ready;};
        a.fill=[this](uint64_t e,uint64_t f,float times,Filled& o)->std::string{CHECK(live.count(e)&&open.count(f)&&times>=1);filledFor=times;o={1,2,2,0};return fills?"":"the game did not take it";};
        a.alive=[this](uint64_t e){return live.count(e)>0;};
        a.move=[this](uint64_t e,const mod::puppet::Transform&){CHECK(live.count(e));++moved;return true;};
        a.changed=[this](const Box& b){marked.push_back(b);};
        a.soft=[this](uint64_t e,bool on){CHECK(live.count(e));softs[e]=on;};a.hide=[this](uint64_t e){CHECK(live.count(e));hidden.insert(e);};
        a.end=[this](uint64_t t,uint64_t){live.erase(t+1000);entity.erase(t);order.push_back("end");};return a;}
};
int main(){
    Uuid u{};CHECK(parseUuid("74e66b9feceb3649ac46efa5e24a7778",u)&&u[0]==0x74&&u[15]==0x78&&!parseUuid("74",u)&&goodLocation("ds/models/a")&&!goodLocation("ds")&&!goodLocation("DS/x"));
    const auto t=placed({1,2,3},90);CHECK(t.position[2]==3&&std::fabs(t.rotation[3]-1)<1e-6&&std::fabs(t.rotation[1]+1)<1e-6);   // its front to the east
    World g;Set s(g.api());std::vector<Want> w{{"a","ds/tent",u,placed({0,0,5},0)},{"b","ds/tent",u,placed({10,0,5},90)},{"far","ds/ruin",u,placed({2000,0,5},0)}};
    uint64_t now=1000;auto run=[&](uint64_t world=7){s.step(w,{0,0,0},world,now,{});now+=100;};
    for(int i=0;i<6;++i)run();
    CHECK(s.standing()==2&&g.live.size()==2&&g.open.size()==1&&g.asked==1);                   // one file for the two of them; the far one is not built
    {auto other=w;other[1].location="ds/wall";CHECK(s.leaving(w).empty()&&s.leaving({})==std::vector<std::string>({"a","b"})&&s.leaving(other)==std::vector<std::string>{"b"}&&s.standing()==2);}   // what would go: only what stands
    w[0].at.position[0]=3;run();CHECK(g.moved==1&&s.standing()==2);run();CHECK(g.moved==1);                  // moved as it stands, once
    w.erase(w.begin(),w.begin()+2);run();CHECK(g.live.empty()&&g.open.size()==1);                  // the pieces first
    now+=KeepFileMs;run();CHECK(g.open.empty()&&g.order.back()=="close"&&s.idle());                // the file a while later
    w={{"hand","ds/tent",u,placed({0,0,5},0),true}};for(int i=0;i<6;++i)run();CHECK(s.standing()==1&&g.softs.size()==1&&g.softs.begin()->second);
    // Let go of: the very piece from the hand is the placed one, and it is solid now; dragged it is not, for as long as that takes.
    {const auto live=g.live;w={{"a","ds/tent",u,placed({1,0,5},0)}};run();CHECK(g.live==live&&!g.softs.begin()->second&&s.standing()==1);w[0].soft=true;run();CHECK(g.softs.begin()->second);w[0].soft=false;run();CHECK(!g.softs.begin()->second&&g.live==live);}
    {const auto& k=*mod::scenerykinds::find("scenery:ruin_buld_p005");const auto x=want("o1",k,{100,200,5},90,15,0);CHECK(x.location=="ds/models/compound_blocks/ruin/building/ruin_buld_p005/base/ruin_buld_p005"&&x.uuid[0]==0xf5);
     CHECK(std::fabs(x.at.position[0]-(100-k.y*.1))<1e-6&&std::fabs(x.at.position[1]-(200+k.x*.1))<1e-6&&std::fabs(x.at.position[2]-6.5-k.up*.1)<1e-6);   // turned east: its front to +x
     {const auto o=placed({10,20,3},90),i=placed({1,2,.5},90),c=compose(o,i);CHECK(std::fabs(c.position[0]-12)<1e-5&&std::fabs(c.position[1]-19)<1e-5&&std::fabs(c.position[2]-3.5)<1e-5&&std::fabs(c.rotation[0]+1)<1e-5&&identity(placed({0,0,0},0))&&!identity(o));}
     // A figure out of the game's files, drawn large: its foot is where it is put, whatever its size.
     {const auto& f=*mod::scenerykinds::find("scenery:figure_higgs");CHECK(f.file&&!f.solid()&&f.h==25&&mod::scenerykinds::location(f)=="ds/models/characters/hgs_higgs/core/hgs_grfg_def_low/model/model");
      for(unsigned size:{100u,1000u,40u}){const auto big=mod::scenerykinds::grown(f,size);const auto w=want("f",big,{100,200,5},0);CHECK(std::fabs(scaleOf(w.at)-f.scale*size/100)<.01&&std::fabs(w.at.position[0]-(100-big.x*.1))<1e-6&&std::fabs(w.at.position[2]-(5+big.up*.1))<1e-6&&w.location==mod::scenerykinds::location(f));}
      CHECK(mod::scenerykinds::grown(f,1000).h==250&&mod::scenerykinds::sizeMost(f)==3000&&mod::scenerykinds::sizeMost(*mod::scenerykinds::find("scenery:helicopter"))<700);}
     const auto r=placed({0,0,0},0,90);CHECK(std::fabs(r.rotation[5]-1)<1e-6&&std::fabs(r.rotation[7]+1)<1e-6);}   // its front straight up
    g.live.clear();for(int i=0;i<6;++i)run(8);CHECK(s.standing()==1&&g.live.size()==1&&g.open.size()==1);   // another world: built again from the same file
    g.live.clear();for(int i=0;i<6;++i)run(8);CHECK(s.standing()==1&&g.live.size()==1);                  // it went by itself: built again
    w[0].location="ds/wall";for(int i=0;i<6;++i)run(8);CHECK(s.standing()==1&&g.live.size()==1&&g.open.size()==2);   // another piece in its place
    w.clear();for(int i=0;i<3;++i){run(8);now+=KeepFileMs;}CHECK(s.idle()&&g.open.empty()&&g.live.empty());
    // The enemies' ground is marked once a piece has come to rest: where it came, where it was and where it is, where it went; never while it is only held.
    {World m;Set x(m.api());const auto& k=*mod::scenerykinds::find("scenery:assh_cntn_b101_c001");auto put=[&](double at,bool soft){return std::vector<Want>{want("o1",k,{at,0,5},90,0,0,soft)};};uint64_t t=1000;auto go=[&](std::vector<Want> v,int n){for(int i=0;i<n;++i)x.step(v,{0,0,0},7,t+=100,{});};
     go(put(0,true),20);CHECK(x.standing()==1&&m.marked.empty());go(put(0,false),10);CHECK(m.marked.size()==1&&m.marked[0][0]<-1&&m.marked[0][1]<-2.9&&m.marked[0][4]>2.9&&m.marked[0][2]<5&&m.marked[0][5]>7);
     m.marked.clear();for(int i=1;i<=10;++i)go(put(i*3.,false),1);CHECK(m.marked.empty());go(put(30,false),10);CHECK(m.marked.size()==2&&m.marked[0][0]<0&&m.marked[1][0]>28);
     m.marked.clear();go(put(30,true),10);CHECK(m.marked.size()==1);m.marked.clear();go({},10);CHECK(m.marked.empty());go(put(0,false),20);m.marked.clear();go({},10);CHECK(m.marked.size()==1);}
    // A hidden one is hidden once, and never the one that is seen next: nor the other way round.
    {World m;Set x(m.api());uint64_t t=1000;Want w{"o1/deck0","ds/road",u,placed({0,0,5},0)};w.hidden=true;for(int i=0;i<6;++i)x.step({w},{0,0,0},7,t+=100,{});CHECK(x.standing()==1&&m.hidden==m.live&&m.marked.empty());
     Want seen{"o2","ds/road",u,placed({9,0,5},0)};for(int i=0;i<6;++i)x.step({seen},{0,0,0},7,t+=100,{});CHECK(x.standing()==1&&m.live.size()==1&&m.hidden.size()==1&&!m.hidden.count(*m.live.begin()));}
    // One that goes on moving by itself marks the ground where it came, and never on its way; it can be put exactly where it belongs.
    {World m;auto api=m.api();unsigned settled=0;api.settle=[&](uint64_t e,uint64_t f,float k){CHECK(m.live.count(e)&&m.open.count(f)&&std::fabs(k-1)<1e-5);++settled;};Set x(api);const auto& k=*mod::scenerykinds::find("scenery:assh_cntn_b101_c001");uint64_t t=1000;
     auto go=[&](double at,int n){auto w=want("o1",k,{at,0,5},90);w.moving=true;for(int i=0;i<n;++i)x.step({w},{0,0,0},7,t+=100,{});};
     go(0,20);CHECK(x.standing()==1&&m.marked.size()==1);m.marked.clear();for(int i=1;i<=30;++i)go(i*.2,1);go(6,20);CHECK(m.marked.empty()&&m.moved==30&&x.carry("o1",placed({7,0,5},90))&&m.moved==31);
     x.settle("o1");x.settle("nobody");CHECK(settled==1);}
    // One that grows is put there anew at once. Once that is its size for good it is made again, to be seen from further; the old one stands until then.
    {World m;auto api=m.api();unsigned settled=0;float drawn=0;api.settle=[&](uint64_t e,uint64_t f,float k){CHECK(m.live.count(e)&&m.open.count(f));drawn=k;++settled;};Set x(api);uint64_t t=1000;
     auto go=[&](double at,float k,int n=1){Want w{"a","ds/tent",u,placed({at,0,5},30)};for(auto& v:w.at.rotation)v*=k;for(int i=0;i<n;++i)x.step({w},{0,0,0},7,t+=100,{});};
     go(0,1,6);CHECK(x.standing()==1&&!settled&&m.filledFor==1);go(3,1,3);CHECK(!settled&&std::fabs(scaleOf(placed({0,0,0},70,20))-1)<1e-6);const auto first=m.live;
     go(3,40,3);CHECK(settled==1&&std::fabs(drawn-40)<1e-2&&m.live==first);go(5,40);CHECK(settled==1);x.settle("a");CHECK(settled==2&&std::fabs(drawn-40)<1e-2);
     go(5,40,3);CHECK(m.live==first&&x.standing()==1);m.entityComes=false;go(5,40,5);CHECK(m.live==first&&!x.standing());                                        // the old one is still there
     m.entityComes=true;go(5,40,2);CHECK(m.live.size()==1&&m.live!=first&&x.standing()==1&&std::fabs(m.filledFor-40)<1e-2&&std::fabs(drawn-40)<1e-2);
     const auto second=m.live;go(5,44,20);CHECK(m.live==second&&std::fabs(drawn-44)<1e-2);                                                                    // a little more is no other distance
     go(5,1);m.entityComes=false;go(5,1,12);CHECK(m.live==second&&!x.standing());const auto moved=m.moved;go(9,1);CHECK(x.standing()==1&&m.live==second&&m.moved==moved+1);   // moved while the new one is on its way: the old one is it again
     m.entityComes=true;go(9,1,20);CHECK(x.standing()==1&&m.live.size()==1&&m.live!=second&&m.filledFor==1);go(9,40,3);m.entityComes=false;go(9,40,9);x.step({},{0,0,0},7,t+=100,{});CHECK(m.live.empty()&&m.entity.empty());m.entityComes=true;
     // It cannot be made again: the one that stands stays, and is not asked for once more in every step.
     {World q;auto api2=q.api();api2.settle=[](uint64_t,uint64_t,float){};Set z(api2);Want w{"c","ds/tent",u,placed({3,0,5},0)};const auto more=[&](float k,int n){auto now=w;for(auto& v:now.at.rotation)v*=k;for(int i=0;i<n;++i)z.step({now},{0,0,0},7,t+=100,{});};more(1,8);const auto stood=q.live;CHECK(z.standing()==1&&stood.size()==1);
      q.fills=false;more(30,30);CHECK(z.standing()==1&&q.live==stood);const auto asked=q.entity.size();more(30,60);CHECK(z.standing()==1&&q.live==stood&&q.entity.size()==asked);}
     // A new one: its entity has no size, so its parts are told as soon as they are there.
     Set y(api);settled=0;Want big{"b","ds/wall",u,placed({0,0,5},0)};for(auto& v:big.at.rotation)v*=12;for(int i=0;i<6;++i)y.step({big},{0,0,0},7,t+=100,{});
     CHECK(std::fabs(scaleOf(straight(big.at))-1)<1e-6&&straight(big.at).position==big.at.position&&std::fabs(m.spawnedAt-1)<1e-6&&y.standing()==1&&settled==1&&std::fabs(drawn-12)<1e-3&&std::fabs(m.filledFor-12)<1e-3);
     // Another world while it is made again: what still stands stays, what went is built once more.
     big.at.rotation=placed({0,0,5},0).rotation;m.entityComes=false;for(int i=0;i<12;++i)y.step({big},{0,0,0},7,t+=100,{});CHECK(!y.standing()&&m.live.size()==1);const auto stood=m.live;y.step({big},{0,0,0},8,t+=100,{});CHECK(y.standing()==1&&m.live==stood);}
    // One that is moving while the game still makes it is not asked for again and again: it comes, and is put where it is by then.
    {World m;Set x(m.api());const auto& k=*mod::scenerykinds::find("scenery:assh_cntn_b101_c001");uint64_t t=1000;m.entityComes=false;auto go=[&](double at,bool moving){auto w=want("o1",k,{at,0,5},90);w.moving=moving;x.step({w},{0,0,0},7,t+=100,{});};
     for(int i=0;i<20;++i)go(i*.3,true);const auto asked=m.entity.size();const auto ended=m.order.size();m.entityComes=true;go(6,true);go(6.3,true);CHECK(asked==1&&ended==0&&x.standing()==1&&m.moved>=1&&m.live.size()==1);}
    // Of many, each is looked at in its turn: what went by itself is there again soon, and no step looks at all of them.
    {World m;auto api=m.api();unsigned looks=0;const auto real=api.alive;api.alive=[&](uint64_t e){++looks;return real(e);};Set x(api);std::vector<Want> v;for(int i=0;i<200;++i)v.push_back({"p"+std::to_string(i),"ds/tent",u,placed({i*2.,0,5},0)});
     uint64_t t=1000;for(int i=0;i<120;++i)x.step(v,{0,0,0},7,t+=100,{});CHECK(x.standing()==200);looks=0;x.step(v,{0,0,0},7,t+=100,{});CHECK(looks<=LooksPerStep);
     m.live.erase(m.live.begin());for(int i=0;i<30;++i)x.step(v,{0,0,0},7,t+=100,{});CHECK(x.standing()==200&&m.live.size()==200);}
    // What the game does not have, does not send or does not take is tried three times, not for ever, and says why.
    for(int k=0;k<4;++k){World b;b.exists=k!=0;b.fileComes=k!=1;b.entityComes=k!=2;b.fills=k!=3;Set x(b.api());std::vector<Want> v{{"a","ds/none",u,placed({0,0,0},0)}};unsigned told=0;
        for(uint64_t i=0;i<3000;++i)x.step(v,{0,0,0},7,1000+i*100,[&](const std::string& l){told+=l.find("SCENERY a ds/none")==0;});
        CHECK(told==Tries&&!x.why("a").empty()&&x.standing()==0&&b.live.empty()&&b.open.empty());}
    if(!failures)std::puts("scenery: one file for many, moved, taken down before its file, rebuilt after a load, given up");return failures?1:0;
}
