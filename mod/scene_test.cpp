// The Strandbox scene (scene.h): every edit undone and done again exactly, a drag as one step, groups, copies, selection
// and pointing, 500 objects edited quickly, and random edits taken back to the start.
#include "scene.h"
#include <chrono>
#include <cmath>
#include <random>
#include "../common/test_support.h"
using namespace mod::scene;
static Object thing(Kind k,double x,double z,const std::string& asset=""){Object o;o.kind=k;o.asset=asset;o.at={x,100,z};return o;}
static bool near(double a,double b){return std::fabs(a-b)<0.01;}
int main(){
    {Scene s;CHECK(s.undo().empty()&&s.redo().empty()&&!s.canUndo());
     const auto a=s.place(thing(Kind::Checkpoint,0,0)),b=s.place(thing(Kind::Enemy,10,0,"mule"));
     CHECK(a=="c1"&&b=="o2"&&s.size()==2&&s.selected()==std::vector<std::string>{b});
     CHECK(s.move({b},{5,0,2})&&near(s.find(b)->at.x,15)&&near(s.find(b)->at.z,2));
     CHECK(!s.move({b},{0,0,0})&&!s.move({"o9"},{1,0,0})&&s.history().size()==3);        // nothing changed: no step
     CHECK(s.undo()=="Moved 1 thing"&&near(s.find(b)->at.x,10)&&s.canRedo());
     CHECK(s.redo()=="Moved 1 thing"&&near(s.find(b)->at.x,15)&&!s.canRedo());
     // A new edit ends what could be done again; a deleted thing's id is never given out again.
     s.undo();CHECK(s.remove({b})&&!s.canRedo()&&!s.find(b)&&s.selected().empty());
     const auto c=s.place(thing(Kind::Checkpoint,1,1));CHECK(c=="c3");
     CHECK(s.undo()=="Placed checkpoint"&&s.undo()=="Deleted 1 thing"&&s.find(b)&&s.find(b)->asset=="mule");}
    // A drag is one step, however many places it went through; a drag back to where it began is none; cancel puts it back.
    {Scene s;const auto a=s.place(thing(Kind::Area,0,0));
     s.begin();CHECK(!s.canUndo());for(int i=0;i<50;++i)s.move({a},{1,0,0});CHECK(s.end("Moved")&&near(s.find(a)->at.x,50)&&s.history().size()==2);
     CHECK(s.undo()=="Moved"&&near(s.find(a)->at.x,0));s.redo();
     s.begin();s.move({a},{3,0,0});s.move({a},{-3,0,0});CHECK(!s.end("Moved")&&s.history().size()==2);
     s.begin();s.move({a},{3,0,0});s.cancel();CHECK(near(s.find(a)->at.x,50)&&s.history().size()==2);}
    // Turning several turns them about their middle, facings with them.
    {Scene s;const auto a=s.place(thing(Kind::Enemy,0,0,"soldier")),b=s.place(thing(Kind::Enemy,10,0,"soldier"));
     CHECK(s.turn({a,b},90)&&near(s.find(a)->at.x,5)&&near(s.find(a)->at.z,-5)&&near(s.find(b)->at.x,5)&&near(s.find(b)->at.z,5)&&near(s.find(a)->yaw,90));
     CHECK(s.turn({a},-100)&&near(s.find(a)->yaw,350)&&near(s.find(a)->at.x,5));CHECK(turned(359,1)==0&&turned(-1,0)==359&&turned(720,0)==0);}
    // A group is chosen as one; its copy is a group of its own; a job has one start.
    {Scene s;const auto a=s.place(thing(Kind::Enemy,0,0,"mule")),b=s.place(thing(Kind::Enemy,4,0,"mule")),st=s.place(thing(Kind::Start,9,9));
     CHECK(!s.group({a})&&s.group({a,b}));s.select(a);CHECK(s.selected().size()==2);
     const auto made=s.copy({a,b,st},{20,0,0});CHECK(made.size()==2&&s.selected()==made&&s.find(made[0])->group==s.find(made[1])->group&&s.find(made[0])->group!=s.find(a)->group);
     s.select(made[0]);CHECK(s.selected()==made);s.select(st,true);CHECK(s.selected().size()==3);s.select(made[1],true);CHECK(s.selected()==std::vector<std::string>{st});
     CHECK(s.ungroup({a,b}));s.select(a);CHECK(s.selected().size()==1);CHECK(s.undo()=="Ungrouped"&&s.undo()=="Copied 2 things"&&s.size()==3);}
    // Pointing: the first thing along the ray, never one behind the camera; far things are easier to hit; next goes around.
    {Scene s;const auto a=s.place(thing(Kind::Checkpoint,50,0)),b=s.place(thing(Kind::Checkpoint,200,5)),back=s.place(thing(Kind::Checkpoint,-20,0));(void)back;
     CHECK(s.pick({0,100,0},{1,100,0})==a);s.remove({a});CHECK(s.pick({0,100,0},{1,100,0})==b);s.move({b},{0,0,10});CHECK(s.pick({0,100,0},{1,100,0}).empty()&&s.pick({0,100,0},{0,100,0}).empty());
     CHECK(s.next("")==b&&s.next(b)==back&&s.next(back)==b&&s.next(b,-1)==back&&Scene().next("").empty());
     CHECK(s.selectWithin({-20,0,0},5)==1&&s.selected()[0]==back);}
    // An area with corners moves and turns whole; a start placed again moves; a loaded list has no steps and frees no number.
    {Scene s;Object o=thing(Kind::Area,10,10);o.corners={{-5,-5},{5,-5},{0,5}};const auto a=s.place(o);s.move({a},{3,0,0});CHECK(s.find(a)->corners==o.corners);
     s.turn({a},90);CHECK(near(s.find(a)->corners[0][0],5)&&near(s.find(a)->corners[0][1],-5)&&near(s.find(a)->at.x,13));
     const auto st=s.place(thing(Kind::Start,0,0));CHECK(st=="start"&&s.place(thing(Kind::Start,7,7))=="start"&&s.size()==2&&near(s.find(st)->at.x,7));
     Scene t;t.load(s.objects());CHECK(t.objects()==s.objects()&&!t.canUndo()&&t.selected().empty()&&t.place(thing(Kind::Checkpoint,1,1))=="c2");}
    // Another game takes an edit: the same scene, no step of its own undo, and no id used twice.
    {Scene s,t;s.place(thing(Kind::Checkpoint,1,1));s.place(thing(Kind::Checkpoint,2,2));s.move({"c1"},{4,0,0});for(auto& e:s.history())t.apply(e);
     CHECK(t.objects()==s.objects()&&!t.canUndo()&&t.place(thing(Kind::Checkpoint,3,3))=="c3");}
    // Random edits, all taken back and all done again: the same lists, in the same order.
    std::mt19937 r(7);
    for(int round=0;round<200;++round){Scene s;std::vector<std::vector<Object>> states{s.objects()};
        for(int i=0;i<40;++i){const size_t steps=s.history().size();std::vector<std::string> some;for(auto& o:s.objects())if(r()%3==0)some.push_back(o.id);
            switch(r()%7){case 0:case 1:s.place(thing(Kind(2+r()%3),double(r()%100),double(r()%100)));break;case 2:s.move(some,{double(r()%9),0,1});break;case 3:s.remove(some);break;
                case 4:s.copy(some,{1,0,1});break;case 5:s.turn(some,float(r()%360));break;case 6:s.group(some);break;}
            if(s.history().size()>steps)states.push_back(s.objects());
            else CHECK(s.objects()==states.back());}
        const auto last=states;while(s.canUndo()){states.pop_back();s.undo();CHECK(s.objects()==states.back());}
        CHECK(states.size()==1);for(size_t i=1;i<last.size();++i){s.redo();CHECK(s.objects()==last[i]);}CHECK(!s.canRedo());}
    // 500 objects: a drag step of all of them, and pointing among them, in well under a frame.
    {Scene s;std::vector<std::string> all;for(int i=0;i<500;++i)all.push_back(s.place(thing(Kind::Enemy,i%25*4,i/25*4,"mule")));
     using C=std::chrono::steady_clock;auto t=C::now();for(int i=0;i<100;++i)s.move(all,{1,0,0});const double move=std::chrono::duration<double,std::milli>(C::now()-t).count()/100;
     s.begin();s.move(all,{1,0,0});t=C::now();for(int i=0;i<100;++i)s.move(all,{1,0,0});const double drag=std::chrono::duration<double,std::milli>(C::now()-t).count()/100;s.end("Moved");
     t=C::now();size_t hit=0;for(int i=0;i<100;++i)hit+=!s.pick({0,200,0},{double(i),100,50}).empty();const double pick=std::chrono::duration<double,std::milli>(C::now()-t).count()/100;
     std::printf("500 objects: move %.2f ms, drag step %.2f ms, point %.3f ms (%zu hits)\n",move,drag,pick,hit);CHECK(move<10&&drag<10&&pick<2);}
    if(!failures)std::puts("scene: edits undone and done again exactly, a drag as one step, groups, copies, pointing, another game's edits, 500 objects");
    return failures?1:0;
}
