#include "scenery.h"
#include "../common/test_support.h"
#include <cmath>
#include <set>
using namespace mod::scenery;
// arenaload.cpp and entityspawn.cpp are the game's side: not reached here (nativeApi throws off Windows).
struct World {
    std::map<uint64_t,std::string> open;std::map<uint64_t,uint64_t> entity;std::set<uint64_t> live;std::vector<std::string> order;uint64_t next=1;
    bool fileComes=true,entityComes=true,fills=true,exists=true;unsigned asked=0,moved=0;
    Api api(){Api a;
        a.open=[this](const std::string& l,const Uuid&,std::string& why)->uint64_t{++asked;if(!exists){why="the game has no such file";return 0;}for(auto& [t,o]:open)CHECK(o!=l);open[next]=l;return next++;};
        a.file=[this](uint64_t f,std::string&){CHECK(open.count(f));return fileComes?File::Ready:File::Loading;};
        a.close=[this](uint64_t f){CHECK(open.erase(f)==1);order.push_back("close");};
        a.spawn=[this](const mod::puppet::Transform&){entity[next]=0;return next++;};
        a.poll=[this](uint64_t t,uint64_t& e){if(!entityComes)return mod::entityspawn::Poll::Loading;e=entity[t]=t+1000;live.insert(e);return mod::entityspawn::Poll::Ready;};
        a.fill=[this](uint64_t e,uint64_t f,Filled& o)->std::string{CHECK(live.count(e)&&open.count(f));o={1,2,2};return fills?"":"the game did not take it";};
        a.alive=[this](uint64_t e){return live.count(e)>0;};
        a.move=[this](uint64_t e,const mod::puppet::Transform&){CHECK(live.count(e));++moved;return true;};
        a.end=[this](uint64_t t,uint64_t){live.erase(t+1000);entity.erase(t);order.push_back("end");};return a;}
};
int main(){
    Uuid u{};CHECK(parseUuid("74e66b9feceb3649ac46efa5e24a7778",u)&&u[0]==0x74&&u[15]==0x78&&!parseUuid("74",u)&&goodLocation("ds/models/a")&&!goodLocation("ds")&&!goodLocation("DS/x"));
    const auto t=placed({1,2,3},90);CHECK(t.position[2]==3&&std::fabs(t.rotation[3]-1)<1e-6&&std::fabs(t.rotation[1]+1)<1e-6);   // its front to the east
    World g;Set s(g.api());std::vector<Want> w{{"a","ds/tent",u,{0,0,5},0},{"b","ds/tent",u,{10,0,5},90},{"far","ds/ruin",u,{2000,0,5},0}};
    uint64_t now=1000;auto run=[&](uint64_t world=7){s.step(w,{0,0,0},world,now,{});now+=100;};
    for(int i=0;i<6;++i)run();
    CHECK(s.standing()==2&&g.live.size()==2&&g.open.size()==1&&g.asked==1);                   // one file for the two of them; the far one is not built
    w[0].at[0]=3;run();CHECK(g.moved==1&&s.standing()==2);run();CHECK(g.moved==1);                  // moved as it stands, once
    w.erase(w.begin(),w.begin()+2);run();CHECK(g.live.empty()&&g.open.size()==1);                  // the pieces first
    now+=KeepFileMs;run();CHECK(g.open.empty()&&g.order.back()=="close"&&s.idle());                // the file a while later
    w={{"a","ds/tent",u,{0,0,5},0}};for(int i=0;i<6;++i)run();CHECK(s.standing()==1);
    g.live.clear();for(int i=0;i<6;++i)run(8);CHECK(s.standing()==1&&g.live.size()==1&&g.open.size()==1);   // another world: built again from the same file
    g.live.clear();for(int i=0;i<6;++i)run(8);CHECK(s.standing()==1&&g.live.size()==1);                  // it went by itself: built again
    w[0].location="ds/wall";for(int i=0;i<6;++i)run(8);CHECK(s.standing()==1&&g.live.size()==1&&g.open.size()==2);   // another piece in its place
    w.clear();for(int i=0;i<3;++i){run(8);now+=KeepFileMs;}CHECK(s.idle()&&g.open.empty()&&g.live.empty());
    // What the game does not have, does not send or does not take is tried three times, not for ever, and says why.
    for(int k=0;k<4;++k){World b;b.exists=k!=0;b.fileComes=k!=1;b.entityComes=k!=2;b.fills=k!=3;Set x(b.api());std::vector<Want> v{{"a","ds/none",u,{0,0,0},0}};unsigned told=0;
        for(uint64_t i=0;i<3000;++i)x.step(v,{0,0,0},7,1000+i*100,[&](const std::string& l){told+=l.find("SCENERY a ds/none")==0;});
        CHECK(told==Tries&&!x.why("a").empty()&&x.standing()==0&&b.live.empty()&&b.open.empty());}
    if(!failures)std::puts("scenery: one file for many, moved, taken down before its file, rebuilt after a load, given up");return failures?1:0;
}
